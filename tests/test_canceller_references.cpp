/// @file test_canceller_references.cpp
/// @brief A Kalman canceller of two references: each reference's novelty discount its own, and the
/// narrowband guard on their power summed bin by bin.
//
// Copyright 2026 Timothy Place
//
// The design's 5.5 left three of MuTap's statistics of one reference without a rule for several,
// and 12.6 chose two by measurement (the transient gate reads the error spectrum alone and needs
// none). Its alternatives are docs/sketches/cancellers/feeds/: reference 0's statistics for every
// reference, and a guard of each reference's own holding its own partitions. Here the rules are run
// open loop on the echo preset in float at 16 kHz, a hop of 128 frames (8 ms, within the priors'
// band, so the discount runs), eight partitions: a silent reference leaves the canceller over the
// other what it is alone, bit for bit; and on the sketch's far ends, a held note on one reference and
// speech on the other in either order, and one talker through two far-room paths who moves, the
// figures the sketch's run.sh prints for the library's rule.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <random>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "cancellers/battery.h"
#include "cancellers/echo_scenario.h"
#include "cancellers/rooms.h"
#include "catenae/canceller.h"

namespace {

    namespace cn = catenae_test::cancellers;

    constexpr std::size_t k_hop  = 128;
    constexpr std::size_t parts  = 8;
    constexpr std::size_t taps   = k_hop * parts;
    constexpr double      k_rate = 16000.0;

    template <std::size_t Refs>
    using stage = catenae::canceller<float, Refs, 1, k_hop, parts, catenae::kalman>;


    /// The sketch's talkers: speech, a noise through two resonances; a held note, a pulse train of
    /// period 53 through a resonance at 300 Hz over a faint noise; or white noise.
    enum class talker { speech, held, white };

    class source {
      public:
        source(talker kind, unsigned seed)
        : m_kind(kind)
        , m_gen(seed) {}

        double next() {
            constexpr double pi   = 3.14159265358979323846;
            const double     a1[] = {-2.0 * 0.97 * std::cos(0.03 * 2.0 * pi * 3.0), 0.97 * 0.97};
            const double     a2[] = {-2.0 * 0.95 * std::cos(0.11 * 2.0 * pi * 3.0), 0.95 * 0.95};
            if (m_kind == talker::white) {
                return m_dist(m_gen);
            }
            if (m_kind == talker::held) {
                double w = (m_n % 53 == 0) ? 7.0 : 0.0;
                w += 0.01 * m_dist(m_gen);
                ++m_n;
                const double b[] = {-2.0 * 0.9 * std::cos(2.0 * pi * 300.0 / k_rate), 0.81};
                w                = w - b[0] * m_s1[0] - b[1] * m_s1[1];
                m_s1[1]          = m_s1[0];
                m_s1[0]          = w;
                return 0.3 * w;
            }
            double w = m_dist(m_gen);
            w        = w - a1[0] * m_s1[0] - a1[1] * m_s1[1];
            m_s1[1]  = m_s1[0];
            m_s1[0]  = w;
            w        = w - a2[0] * m_s2[0] - a2[1] * m_s2[1];
            m_s2[1]  = m_s2[0];
            m_s2[0]  = w;
            return 0.1 * w;
        }

      private:
        talker                m_kind;
        std::mt19937          m_gen;
        cn::normal<double>    m_dist{0.0, 1.0};
        std::array<double, 2> m_s1{};
        std::array<double, 2> m_s2{};
        std::size_t           m_n = 0;
    };


    /// A path's next output over a ring of its history.
    class fir {
      public:
        explicit fir(std::vector<double> h)
        : m_h(std::move(h))
        , m_x(m_h.size(), 0.0) {}

        double step(double v) {
            m_at       = (m_at + m_x.size() - 1) % m_x.size();
            m_x[m_at]  = v;
            double acc = 0.0;
            for (std::size_t k = 0; k < m_h.size(); ++k) {
                acc += m_h[k] * m_x[(m_at + k) % m_x.size()];
            }
            return acc;
        }

      private:
        std::vector<double> m_h;
        std::vector<double> m_x;
        std::size_t         m_at = 0;
    };


    /// A canceller with its state and workspace on the heap, run a hop at a time.
    template <std::size_t Refs>
    struct dut {
        using stage_type = stage<Refs>;
        stage_type                                      c;
        std::unique_ptr<typename stage_type::state>     st  = std::make_unique<typename stage_type::state>();
        std::unique_ptr<typename stage_type::workspace> ws  = std::make_unique<typename stage_type::workspace>();
        std::vector<float>                              in  = std::vector<float>((Refs + 1) * k_hop);
        std::vector<float>                              out = std::vector<float>((Refs + 2) * k_hop);

        explicit dut(const stage_type& s)
        : c(s) {
            c.reset(*st);
        }

        /// One hop of the references x[r] and the microphone y; out holds the references, the
        /// residual and the estimate.
        void run(const std::array<const double*, Refs>& x, const double* y) {
            for (std::size_t i = 0; i < k_hop; ++i) {
                for (std::size_t r = 0; r < Refs; ++r) {
                    in[i * (Refs + 1) + r] = static_cast<float>(x[r][i]);
                }
                in[i * (Refs + 1) + Refs] = static_cast<float>(y[i]);
            }
            c.run(*st, *ws, catenae::span<const float>(in.data(), in.size()),
                  catenae::span<float>(out.data(), out.size()));
        }

        float residual(std::size_t i) const {
            return out[i * (Refs + 2) + Refs];
        }

        float estimate(std::size_t i) const {
            return out[i * (Refs + 2) + Refs + 1];
        }

        std::vector<float> path(std::size_t r) {
            std::vector<float> t(taps);
            stage_type::path(*st, *ws, 0, r, catenae::span<float>(t.data(), t.size()));
            return t;
        }
    };


    /// The echo preset at 16 kHz, its novelty discount and narrowband guard on or off.
    template <std::size_t Refs>
    stage<Refs> echo(bool novelty, bool guard) {
        auto spec = stage<Refs>::spec_type::echo(static_cast<float>(k_rate));
        if (!novelty) {
            spec = spec.with_novelty_smoothing(0.0f);
        }
        if (!guard) {
            spec = spec.with_narrowband_guard(0.0f);
        }
        const auto made = stage<Refs>::from_spec(spec);
        EXPECT_TRUE(made.has_value());
        return made.value();
    }


    // A silent reference adds nothing to the discount, which is each reference's own, or to the
    // power the guard reads, which is summed: two seconds of a held note and two of speech through a
    // path, the second reference silent or the first, give the residual and the estimate of the
    // canceller over the live reference alone, bit for bit, with the discount and the guard each
    // moving that canceller's output. Under reference 0's statistics for both, the silent reference
    // first would turn the guard off.
    // @relation(CAT-CANCELLER-051, CAT-CANCELLER-052, scope=function)
    TEST(canceller_references, ASilentReferenceLeavesTheOtherAsItIsAlone) {
        const std::vector<double>       f = cn::random_decaying_rir<double>(taps - 64, 31);
        fir                             path(f);
        source                          held(talker::held, 7);
        source                          speech(talker::speech, 8);
        std::mt19937                    noise_gen(9);
        cn::normal<double>              noise(0.0, 1.0);
        dut<1>                          alone(echo<1>(true, true));
        dut<1>                          no_guard(echo<1>(true, false));
        dut<1>                          no_discount(echo<1>(false, true));
        dut<2>                          second_silent(echo<2>(true, true));
        dut<2>                          first_silent(echo<2>(true, true));
        std::array<double, k_hop>       x{};
        std::array<double, k_hop>       y{};
        const std::array<double, k_hop> zero{};
        const auto                      hops = static_cast<std::size_t>(4.0 * k_rate / static_cast<double>(k_hop));
        bool                            same = true;
        bool                            guard_acts    = false;
        bool                            discount_acts = false;
        for (std::size_t blk = 0; blk < hops; ++blk) {
            source& talking = blk < hops / 2 ? held : speech;
            for (std::size_t i = 0; i < k_hop; ++i) {
                x[i] = talking.next();
                y[i] = path.step(x[i]) + 1e-4 * noise(noise_gen);
            }
            alone.run({x.data()}, y.data());
            no_guard.run({x.data()}, y.data());
            no_discount.run({x.data()}, y.data());
            second_silent.run({x.data(), zero.data()}, y.data());
            first_silent.run({zero.data(), x.data()}, y.data());
            for (std::size_t i = 0; i < k_hop; ++i) {
                same = same && cn::same_bits(alone.residual(i), second_silent.residual(i))
                       && cn::same_bits(alone.estimate(i), second_silent.estimate(i))
                       && cn::same_bits(alone.residual(i), first_silent.residual(i))
                       && cn::same_bits(alone.estimate(i), first_silent.estimate(i));
                guard_acts    = guard_acts || !cn::same_bits(alone.residual(i), no_guard.residual(i));
                discount_acts = discount_acts || !cn::same_bits(alone.residual(i), no_discount.residual(i));
            }
        }
        EXPECT_TRUE(same);
        EXPECT_TRUE(guard_acts);
        EXPECT_TRUE(discount_acts);
    }

#if CATENAE_TEST_CANCELLER_LONG

    /// h at unit energy.
    std::vector<double> unit(std::vector<double> h) {
        double e = 0.0;
        for (const double v : h) {
            e += v * v;
        }
        for (double& v : h) {
            v /= std::sqrt(e);
        }
        return h;
    }


    /// The sketch's scene over 30 s: two references and one microphone, each path 960 taps; a far end
    /// of one talker through two far-room paths of 96 taps, who moves at 15 s, or of two talkers.
    struct far_end {
        talker a;
        talker b;
        bool   stereo;
    };

    /// What a scene measured: each path's misalignment at the end, and the echo's suppression over
    /// each half second.
    struct far_end_result {
        double              path0 = 0.0;
        double              path1 = 0.0;
        std::vector<double> suppression;
    };

    far_end_result run_far_end(const far_end& s, bool novelty, bool guard) {
        dut<2>                    d(echo<2>(novelty, guard));
        const std::vector<double> f0 = cn::random_decaying_rir<double>(taps - 64, 31);
        const std::vector<double> f1 = cn::random_decaying_rir<double>(taps - 64, 32);
        fir                       p0(f0);
        fir                       p1(f1);
        fir                       g0(unit(cn::random_decaying_rir<double>(96, 41)));
        fir                       g1(unit(cn::random_decaying_rir<double>(96, 42)));
        source                    a(s.a, 7);
        source                    b(s.b, 8);
        std::mt19937              noise_gen(9);
        cn::normal<double>        noise(0.0, 1.0);
        std::array<double, k_hop> x0{};
        std::array<double, k_hop> x1{};
        std::array<double, k_hop> echo_part{};
        std::array<double, k_hop> y{};
        const auto                hops     = static_cast<std::size_t>(30.0 * k_rate / static_cast<double>(k_hop));
        const auto                move     = static_cast<std::size_t>(15.0 * k_rate / static_cast<double>(k_hop));
        const auto                half     = static_cast<std::size_t>(0.5 * k_rate / static_cast<double>(k_hop));
        double                    echo_sum = 0.0;
        double                    left_sum = 0.0;
        far_end_result            res;
        for (std::size_t blk = 0; blk < hops; ++blk) {
            if (blk == move && s.stereo) {
                g1 = fir(unit(cn::random_decaying_rir<double>(96, 43)));
            }
            for (std::size_t i = 0; i < k_hop; ++i) {
                const double va = a.next();
                if (s.stereo) {
                    x0[i] = g0.step(va) + 1e-3 * noise(noise_gen);
                    x1[i] = g1.step(va) + 1e-3 * noise(noise_gen);
                }
                else {
                    x0[i] = va;
                    x1[i] = b.next();
                }
                echo_part[i] = p0.step(x0[i]) + p1.step(x1[i]);
                y[i]         = echo_part[i] + 1e-4 * noise(noise_gen);
            }
            d.run({x0.data(), x1.data()}, y.data());
            for (std::size_t i = 0; i < k_hop; ++i) {
                const double left = static_cast<double>(d.residual(i)) - (y[i] - echo_part[i]);
                echo_sum += echo_part[i] * echo_part[i];
                left_sum += left * left;
            }
            if ((blk + 1) % half == 0) {
                res.suppression.push_back(10.0 * std::log10(echo_sum / (left_sum + 1e-300)));
                echo_sum = 0.0;
                left_sum = 0.0;
            }
        }
        res.path0 = cn::misalignment_db(f0, d.path(0));
        res.path1 = cn::misalignment_db(f1, d.path(1));
        return res;
    }

    void print_far_end(const char* what, const far_end_result& r) {
        std::printf("[ references ] %s: misalignment %.1f %.1f dB; suppression per 0.5 s:", what, r.path0, r.path1);
        for (const double v : r.suppression) {
            std::printf(" %.0f", v);
        }
        std::printf("\n");
    }

    /// The least of v over [from, to), to past the end meaning the end.
    double least_in(const std::vector<double>& v, std::size_t from, std::size_t to = SIZE_MAX) {
        double least = v.at(from);
        for (std::size_t i = from; i < std::min(to, v.size()); ++i) {
            least = std::min(least, v[i]);
        }
        return least;
    }


    // The guard holds every reference while the references' summed power is concentrated, the same
    // whichever carries what. With a held note on one reference and speech on the other, under the
    // echo preset, speech's path ends at -13.1 dB of misalignment with the note on reference 0 and
    // -13.4 dB with it on reference 1, the note's path at +0.1 and -0.1, the suppression 34 to 36 dB
    // and 29 to 31 over the last 15 s; without the two statistics speech's path reaches -30.8 and
    // -33.0, which is what the guard costs. Under reference 0's guard speech's path reached -13.4 and
    // -32.7, by which reference it was on. And one talker's held note through two far-room paths, the
    // talker moving at 15 s: the suppression is 15 dB in the half second after the move and 40 dB in
    // the next, where reference 0's guard, its path unmoved, held it at 3 to 4 dB for the 15 s left,
    // and a guard of each reference's own left 18 to 21 dB on the two talkers.
    // @relation(CAT-CANCELLER-053, scope=function)
    TEST(canceller_references, TheGuardHoldsBothReferencesWhicheverCarriesTheNote) {
        const far_end_result note_first   = run_far_end({talker::held, talker::speech, false}, true, true);
        const far_end_result speech_first = run_far_end({talker::speech, talker::held, false}, true, true);
        const far_end_result moving       = run_far_end({talker::held, talker::held, true}, true, true);
        print_far_end("held note + speech", note_first);
        print_far_end("speech + held note", speech_first);
        print_far_end("one held note through two far-room paths, moving at 15 s", moving);
        EXPECT_LT(note_first.path1, -12.0);
        EXPECT_LT(speech_first.path0, -12.0);
        EXPECT_NEAR(note_first.path1, speech_first.path0, 1.0);
        EXPECT_GT(note_first.path0, -1.0);
        EXPECT_GT(speech_first.path1, -1.0);
        EXPECT_GT(least_in(note_first.suppression, 30), 33.0);
        EXPECT_GT(least_in(speech_first.suppression, 30), 28.0);
        EXPECT_GT(least_in(moving.suppression, 31), 38.0);
    }


    // Each reference's discount is of its own spectra: with the discount alone, a held note on one
    // reference and speech on the other, speech's path ends at -30.2 dB with the note on reference 0
    // and -30.8 with it on reference 1, 0.6 dB apart, where reference 0's discount for both left
    // -29.3 and -32.7, 3.4 dB apart.
    // @relation(CAT-CANCELLER-054, scope=function)
    TEST(canceller_references, EachReferencesDiscountIsItsOwn) {
        const far_end_result note_first   = run_far_end({talker::held, talker::speech, false}, true, false);
        const far_end_result speech_first = run_far_end({talker::speech, talker::held, false}, true, false);
        print_far_end("held note + speech, the discount alone", note_first);
        print_far_end("speech + held note, the discount alone", speech_first);
        EXPECT_LT(note_first.path1, -29.0);
        EXPECT_LT(speech_first.path0, -29.0);
        EXPECT_NEAR(note_first.path1, speech_first.path0, 1.0);
    }


    // Without decorrelation a far end of one talker through two far-room paths leaves the two echo
    // paths unidentified (the non-uniqueness of Sondhi, Morgan and Hall), and a talker who moves
    // takes the suppression down: speech's paths end at -4.0 and -6.4 dB, its suppression 48 dB
    // before the move, 11 in the half second after, 46 by 5 s and 48 by 6.5 s; white noise's paths
    // at -3.2 and -5.1, its suppression 55 to 57 dB before, 9 after and 55 by 10 s.
    // @relation(CAT-CANCELLER-055, scope=function)
    TEST(canceller_references, AStereoFarEndIsNotIdentifiedWithoutDecorrelation) {
        const far_end_result speech = run_far_end({talker::speech, talker::speech, true}, true, true);
        const far_end_result white  = run_far_end({talker::white, talker::white, true}, true, true);
        print_far_end("one talker's speech through two far-room paths, moving at 15 s", speech);
        print_far_end("white noise through two far-room paths, moving at 15 s", white);
        for (const far_end_result* r : {&speech, &white}) {
            EXPECT_GT(r->path0, -8.0);
            EXPECT_GT(r->path1, -8.0);
            EXPECT_GT(least_in(r->suppression, 20, 30), 45.0);
            EXPECT_LT(r->suppression.at(30), 15.0);
        }
    }

#endif

} // namespace
