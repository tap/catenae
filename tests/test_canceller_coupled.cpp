/// @file test_canceller_coupled.cpp
/// @brief The coupled Kalman core: `kalman` at one reference and beside a silent reference, bit
/// for bit, its covariances held, and a stereo far end and two far ends of their own measured.
//
// Copyright 2026 Timothy Place
//
// The coupled core (docs/design/joint_update.md) holds, per partition and bin, the covariance
// between two references' filter values and updates them together. Here it is run open loop on the
// echo preset in float at 16 kHz, a hop of 128 frames, eight partitions, as
// test_canceller_references.cpp runs the diagonal form: at one reference, and over a reference
// silent since reset, it is `kalman` bit for bit; its state costs the other cores nothing. On the
// hosts, beside the diagonal form: a stereo far end through a half-wave nonlinearity, two far ends
// of their own, and two references alike in float, where the holds keep every value finite.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <memory>
#include <random>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "cancellers/battery.h"
#include "cancellers/echo_scenario.h"
#include "cancellers/rooms.h"
#include "catenae/canceller.h"
#include "catenae/half_wave_decorrelator.h"

namespace {

    namespace cn = catenae_test::cancellers;

    constexpr std::size_t k_hop  = 128;
    constexpr std::size_t parts  = 8;
    constexpr std::size_t taps   = k_hop * parts;
    constexpr double      k_rate = 16000.0;

    template <typename S, std::size_t Refs, typename Core>
    using stage = catenae::canceller<S, Refs, 1, k_hop, parts, Core>;


    /// The references battery's talkers: speech, a noise through two resonances; a held note, a
    /// pulse train of period 53 through a resonance at 300 Hz over a faint noise; or white noise.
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
    template <typename S, std::size_t Refs, typename Core>
    struct dut {
        using stage_type = stage<S, Refs, Core>;
        stage_type                                      c;
        std::unique_ptr<typename stage_type::state>     st  = std::make_unique<typename stage_type::state>();
        std::unique_ptr<typename stage_type::workspace> ws  = std::make_unique<typename stage_type::workspace>();
        std::vector<S>                                  in  = std::vector<S>((Refs + 1) * k_hop);
        std::vector<S>                                  out = std::vector<S>((Refs + 2) * k_hop);

        explicit dut(const stage_type& s)
        : c(s) {
            c.reset(*st);
        }

        /// One hop of the references x[r] and the microphone y; out holds the references, the
        /// residual and the estimate.
        void run(const std::array<const double*, Refs>& x, const double* y) {
            for (std::size_t i = 0; i < k_hop; ++i) {
                for (std::size_t r = 0; r < Refs; ++r) {
                    in[i * (Refs + 1) + r] = static_cast<S>(x[r][i]);
                }
                in[i * (Refs + 1) + Refs] = static_cast<S>(y[i]);
            }
            c.run(*st, *ws, catenae::span<const S>(in.data(), in.size()), catenae::span<S>(out.data(), out.size()));
        }

        S residual(std::size_t i) const {
            return out[i * (Refs + 2) + Refs];
        }

        S estimate(std::size_t i) const {
            return out[i * (Refs + 2) + Refs + 1];
        }

        /// Reference r's path to the microphone, as the filter holds it.
        std::vector<S> path(std::size_t r) {
            std::vector<S> t(taps);
            stage_type::path(*st, *ws, 0, r, catenae::span<S>(t.data(), t.size()));
            return t;
        }
    };


    /// The echo preset at 16 kHz, its novelty discount and narrowband guard on or off.
    template <typename S, std::size_t Refs, typename Core>
    stage<S, Refs, Core> echo(bool novelty, bool guard) {
        auto spec = stage<S, Refs, Core>::spec_type::echo(static_cast<S>(k_rate));
        if (!novelty) {
            spec = spec.with_novelty_smoothing(S(0));
        }
        if (!guard) {
            spec = spec.with_narrowband_guard(S(0));
        }
        const auto made = stage<S, Refs, Core>::from_spec(spec);
        EXPECT_TRUE(made.has_value());
        return made.value();
    }


    // The scene's length: four seconds on the hosts, one under an emulator, where four took the
    // soft-float M4 822 s of its image's 1,200 and the M55, whose image runs near its limit, 73 to
    // 126 s.
#if defined(CATENAE_TEST_EMULATED)
    constexpr double k_identity_seconds = 1.0;
#else
    constexpr double k_identity_seconds = 4.0;
#endif


    /// A held note and then speech through a path, half the scene each: whether the coupled core
    /// over the live reference, a second silent beside it first or second, gave `kalman` alone's
    /// residual and estimate, bit for bit.
    template <typename S>
    bool silent_reference_is_kalman(bool novelty, bool guard) {
        const std::vector<double>          f = cn::random_decaying_rir<double>(taps - 64, 31);
        fir                                path(f);
        source                             held(talker::held, 7);
        source                             speech(talker::speech, 8);
        std::mt19937                       noise_gen(9);
        cn::normal<double>                 noise(0.0, 1.0);
        dut<S, 1, catenae::kalman>         alone(echo<S, 1, catenae::kalman>(novelty, guard));
        dut<S, 1, catenae::coupled_kalman> one(echo<S, 1, catenae::coupled_kalman>(novelty, guard));
        dut<S, 2, catenae::coupled_kalman> second_silent(echo<S, 2, catenae::coupled_kalman>(novelty, guard));
        dut<S, 2, catenae::coupled_kalman> first_silent(echo<S, 2, catenae::coupled_kalman>(novelty, guard));
        std::array<double, k_hop>          x{};
        std::array<double, k_hop>          y{};
        const std::array<double, k_hop>    zero{};
        const auto hops = static_cast<std::size_t>(k_identity_seconds * k_rate / static_cast<double>(k_hop));
        bool       same = true;
        for (std::size_t blk = 0; blk < hops; ++blk) {
            source& talking = blk < hops / 2 ? held : speech;
            for (std::size_t i = 0; i < k_hop; ++i) {
                x[i] = talking.next();
                y[i] = path.step(x[i]) + 1e-4 * noise(noise_gen);
            }
            alone.run({x.data()}, y.data());
            one.run({x.data()}, y.data());
            second_silent.run({x.data(), zero.data()}, y.data());
            first_silent.run({zero.data(), x.data()}, y.data());
            for (std::size_t i = 0; i < k_hop; ++i) {
                same = same && cn::same_bits(alone.residual(i), one.residual(i))
                       && cn::same_bits(alone.estimate(i), one.estimate(i))
                       && cn::same_bits(alone.residual(i), second_silent.residual(i))
                       && cn::same_bits(alone.estimate(i), second_silent.estimate(i))
                       && cn::same_bits(alone.residual(i), first_silent.residual(i))
                       && cn::same_bits(alone.estimate(i), first_silent.estimate(i));
            }
        }
        return same;
    }


    // @relation(CAT-CANCELLER-060, CAT-CANCELLER-051, scope=function)
    TEST(canceller_coupled, OneReferenceAndASilentReferenceAreKalman) {
        for (const bool novelty : {true, false}) {
            for (const bool guard : {true, false}) {
                EXPECT_TRUE(silent_reference_is_kalman<float>(novelty, guard)) << novelty << guard;
                EXPECT_TRUE(silent_reference_is_kalman<double>(novelty, guard)) << novelty << guard;
            }
        }
    }


    // A third core costs the other two nothing: a Kalman state holds one covariance's worth, and
    // an NLMS state its cross-spectra, as before; the coupled core's state at one reference is
    // `kalman`'s, and at two `kalman`'s with each microphone's partitions' covariances in its place.
    // @relation(CAT-CANCELLER-060, scope=function)
    TEST(canceller_coupled, ItsCovariancesCostTheOtherCoresNothing) {
        using kalman_1  = stage<float, 1, catenae::kalman>::state;
        using kalman_2  = stage<float, 2, catenae::kalman>::state;
        using coupled_1 = stage<float, 1, catenae::coupled_kalman>::state;
        using coupled_2 = stage<float, 2, catenae::coupled_kalman>::state;
        using nlms_2    = stage<float, 2, catenae::nlms>::state;
        using value     = typename decltype(kalman_2::cross)::value_type;
        static_assert(std::tuple_size<decltype(kalman_1::cross)>::value == 1, "a Kalman state holds one value");
        static_assert(std::tuple_size<decltype(kalman_2::cross)>::value == 1, "at any count of references");
        static_assert(std::tuple_size<decltype(nlms_2::cross)>::value == 2 * parts * (k_hop + 1),
                      "an NLMS state its cross-spectra");
        static_assert(std::tuple_size<decltype(coupled_2::cross)>::value == parts * (k_hop + 1),
                      "a coupled state each partition's covariance in each bin");
        static_assert(sizeof(coupled_1) == sizeof(kalman_1), "at one reference the coupled core is kalman");
        static_assert(sizeof(coupled_2) == sizeof(kalman_2) + (parts * (k_hop + 1) - 1) * sizeof(value),
                      "at two it holds the covariances and nothing else");
        static_assert(catenae::is_stage<stage<float, 2, catenae::coupled_kalman>>::value, "it is a stage");
        static_assert(catenae::is_stage<stage<double, 2, catenae::coupled_kalman>>::value, "in double too");
        SUCCEED();
    }


#if CATENAE_TEST_CANCELLER_LINES // the pins: Hexagon and the M55's legs run them under QEMU
    /// The corpus through a canceller of two references, its far end through Benesty, Morgan and
    /// Sondhi's half-wave nonlinearity at 0.5, the library's `half_wave_decorrelator`, x + (x + |x|) / 4
    /// and x + (x - |x|) / 4, and its microphone as it is: its pin over the residual and the estimate,
    /// hop by hop.
    template <typename C>
    std::uint64_t coupled_line(const C& c) {
        using sample                         = cn::value_of<C>;
        using decorrelator                   = catenae::half_wave_decorrelator<sample, 2>;
        constexpr std::size_t            hop = C::input_group;
        cn::memory<C>                    m(c);
        cn::corpus_source<sample>        src(cn::scene::corpus);
        cn::fingerprint                  fp;
        std::vector<sample>              in(3 * hop);
        std::vector<sample>              out(4 * hop);
        std::vector<sample>              e(hop);
        std::vector<sample>              est(hop);
        std::vector<sample>              pair(2 * hop);
        const decorrelator               half_wave{sample(0.5)};
        typename decorrelator::state     none{};
        typename decorrelator::workspace nothing{};
        for (std::size_t blk = 0; blk < cn::corpus_hops; ++blk) {
            src.generate(blk);
            for (std::size_t at = 0; at < cn::corpus_hop; at += hop) {
                for (std::size_t i = 0; i < hop; ++i) {
                    pair[2 * i]     = src.x()[at + i];
                    pair[2 * i + 1] = src.x()[at + i];
                }
                static_cast<void>(half_wave.run(none, nothing, pair, pair));
                for (std::size_t i = 0; i < hop; ++i) {
                    in[3 * i]     = pair[2 * i];
                    in[3 * i + 1] = pair[2 * i + 1];
                    in[3 * i + 2] = src.y()[at + i];
                }
                EXPECT_EQ(c.run(*m.state, *m.workspace, in, out), hop);
                for (std::size_t i = 0; i < hop; ++i) {
                    e[i]   = out[4 * i + 2];
                    est[i] = out[4 * i + 3];
                }
                fp.mix(e.data(), hop);
                fp.mix(est.data(), hop);
            }
        }
        return fp.value();
    }


    // The coupled core's lines, catenae's own: MuTap has no coupled form.
    // @relation(CAT-CANCELLER-060, scope=function)
    TEST(canceller_coupled, ItWritesItsLines) {
        using f_t = catenae::canceller<float, 2, 1, 256, 8, catenae::coupled_kalman>;
        using d_t = catenae::canceller<double, 2, 1, 256, 8, catenae::coupled_kalman>;
        cn::expect_pin<float>(cn::pin_coupled,
                              coupled_line(f_t{f_t::design_type::from_table(cn::kalman_echo_256<float>())}));
        cn::expect_pin<double>(cn::pin_coupled,
                               coupled_line(d_t{d_t::design_type::from_table(cn::kalman_echo_256<double>())}));
    }
#endif


// The hosts' checks: the stereo far end took 275 s on the M55 under QEMU, whose image passes 800 s
// without it, and the two far ends and the alike scenes are as long again.
#if !defined(CATENAE_TEST_EMULATED)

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


    /// v advanced n units in its last place.
    template <typename S>
    S up(S v, int n) {
        for (int i = 0; i < n; ++i) {
            v = std::nextafter(v, std::numeric_limits<S>::infinity());
        }
        return v;
    }


    /// What the holds cannot hide in one microphone's state after a hop: a variance or a covariance
    /// not a number, a variance below 0, or a covariance past the product of its variances by more
    /// than the clamp's own rounding, four units in the last place of the product. The variances
    /// alone where the core holds no covariance.
    template <typename S, std::size_t Hop, std::size_t Parts, typename State>
    std::size_t broken(const State& st, bool coupled) {
        constexpr std::size_t bins = Hop + 1;
        std::size_t           n    = 0;
        for (std::size_t p = 0; p < Parts; ++p) {
            for (std::size_t k = 0; k < bins; ++k) {
                const S v0  = st.variance[p * bins + k];
                const S v1  = st.variance[(Parts + p) * bins + k];
                bool    bad = !std::isfinite(v0) || !std::isfinite(v1) || v0 < S(0) || v1 < S(0);
                if (coupled) {
                    const auto c  = st.cross[p * bins + k];
                    const S    m2 = c.re * c.re + c.im * c.im;
                    bad           = bad || !std::isfinite(c.re) || !std::isfinite(c.im) || m2 > up(v0 * v1, 4);
                }
                n += bad ? 1 : 0;
            }
        }
        return n;
    }


    /// The references battery's scene over 30 s: two references and one microphone, each path 960
    /// taps; a far end of one talker through two far-room paths of 96 taps, who moves at 15 s, or
    /// of two talkers; each reference through Benesty, Morgan and Sondhi's half-wave nonlinearity at
    /// a factor `alpha`, x0 + alpha (x0 + |x0|) / 2 and x1 + alpha (x1 - |x1|) / 2, by the library's
    /// `half_wave_decorrelator`.
    struct far_end {
        talker a;
        talker b;
        bool   stereo;
        double alpha;
    };

    /// What a scene measured: each path's misalignment at the end, the echo's suppression over each
    /// half second, and the bins the holds could not hide.
    struct far_end_result {
        double              path0 = 0.0;
        double              path1 = 0.0;
        std::vector<double> suppression;
        std::size_t         broken = 0;
    };

    template <typename Core>
    far_end_result run_far_end(const far_end& s, bool novelty, bool guard) {
        dut<float, 2, Core>                                   d(echo<float, 2, Core>(novelty, guard));
        const std::vector<double>                             f0 = cn::random_decaying_rir<double>(taps - 64, 31);
        const std::vector<double>                             f1 = cn::random_decaying_rir<double>(taps - 64, 32);
        fir                                                   p0(f0);
        fir                                                   p1(f1);
        fir                                                   g0(unit(cn::random_decaying_rir<double>(96, 41)));
        fir                                                   g1(unit(cn::random_decaying_rir<double>(96, 42)));
        source                                                a(s.a, 7);
        source                                                b(s.b, 8);
        std::mt19937                                          noise_gen(9);
        cn::normal<double>                                    noise(0.0, 1.0);
        std::array<double, k_hop>                             x0{};
        std::array<double, k_hop>                             x1{};
        std::array<double, k_hop>                             echo_part{};
        std::array<double, k_hop>                             y{};
        std::array<double, 2 * k_hop>                         pair{};
        const catenae::half_wave_decorrelator<double, 2>      half_wave{s.alpha};
        catenae::half_wave_decorrelator<double, 2>::state     none{};
        catenae::half_wave_decorrelator<double, 2>::workspace nothing{};
        const auto     hops     = static_cast<std::size_t>(30.0 * k_rate / static_cast<double>(k_hop));
        const auto     move     = static_cast<std::size_t>(15.0 * k_rate / static_cast<double>(k_hop));
        const auto     half     = static_cast<std::size_t>(0.5 * k_rate / static_cast<double>(k_hop));
        double         echo_sum = 0.0;
        double         left_sum = 0.0;
        far_end_result res;
        for (std::size_t blk = 0; blk < hops; ++blk) {
            if (blk == move && s.stereo) {
                g1 = fir(unit(cn::random_decaying_rir<double>(96, 43)));
            }
            for (std::size_t i = 0; i < k_hop; ++i) {
                const double va = a.next();
                if (s.stereo) {
                    pair[2 * i]     = g0.step(va) + 1e-3 * noise(noise_gen);
                    pair[2 * i + 1] = g1.step(va) + 1e-3 * noise(noise_gen);
                }
                else {
                    pair[2 * i]     = va;
                    pair[2 * i + 1] = b.next();
                }
                y[i] = 1e-4 * noise(noise_gen); // the near end's noise, drawn in its turn
            }
            static_cast<void>(half_wave.run(none, nothing, pair, pair));
            for (std::size_t i = 0; i < k_hop; ++i) {
                x0[i]        = pair[2 * i];
                x1[i]        = pair[2 * i + 1];
                echo_part[i] = p0.step(x0[i]) + p1.step(x1[i]);
                y[i]         = echo_part[i] + y[i];
            }
            d.run({x0.data(), x1.data()}, y.data());
            res.broken += broken<float, k_hop, parts>(*d.st, std::is_same<Core, catenae::coupled_kalman>::value);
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

    /// The least of v over [from, to), to past the end meaning the end.
    double least_in(const std::vector<double>& v, std::size_t from, std::size_t to = SIZE_MAX) {
        double least = v.at(from);
        for (std::size_t i = from; i < std::min(to, v.size()); ++i) {
            least = std::min(least, v[i]);
        }
        return least;
    }

    /// The half seconds after the move until the suppression comes back within 3 dB of its least
    /// over 10 to 15 s, each rounded to a whole dB as the windows are printed, or the time to the
    /// end where it does not.
    double back_after_move(const std::vector<double>& v) {
        const double before = std::nearbyint(least_in(v, 20, 30));
        for (std::size_t i = 30; i < v.size(); ++i) {
            if (std::nearbyint(v[i]) >= before - 3.0) {
                return 0.5 * static_cast<double>(i - 29);
            }
        }
        return 0.5 * static_cast<double>(v.size() - 29);
    }

    void print_far_end(const char* form, const char* what, const far_end_result& r) {
        std::printf("[ coupled ] %s, %s: paths %.1f %.1f dB; suppression %.0f dB over 10-15 s, %.0f after the move, "
                    "back in %.1f s, %.0f over 25-30 s; %u bins past their holds; per 0.5 s:",
                    form, what, r.path0, r.path1, least_in(r.suppression, 20, 30), r.suppression.at(30),
                    back_after_move(r.suppression), least_in(r.suppression, 50, 60), static_cast<unsigned>(r.broken));
        for (const double v : r.suppression) {
            std::printf(" %.0f", v);
        }
        std::printf("\n");
        std::fflush(stdout);
    }


    // @relation(CAT-CANCELLER-063, CAT-CANCELLER-065, scope=function)
    TEST(canceller_coupled, AStereoFarEnd) {
        struct row {
            const char* name;
            far_end     scene;
        };
        const row rows[] = {
            {"speech", {talker::speech, talker::speech, true, 0.0}},
            {"white noise", {talker::white, talker::white, true, 0.0}},
            {"speech, a = 0.1", {talker::speech, talker::speech, true, 0.1}},
            {"speech, a = 0.2", {talker::speech, talker::speech, true, 0.2}},
            {"speech, a = 0.3", {talker::speech, talker::speech, true, 0.3}},
            {"speech, a = 0.5", {talker::speech, talker::speech, true, 0.5}},
            {"white noise, a = 0.5", {talker::white, talker::white, true, 0.5}},
        };
        for (const row& r : rows) {
            SCOPED_TRACE(r.name);
            const far_end_result diagonal = run_far_end<catenae::kalman>(r.scene, true, true);
            const far_end_result coupled  = run_far_end<catenae::coupled_kalman>(r.scene, true, true);
            print_far_end("diagonal", r.name, diagonal);
            print_far_end("coupled", r.name, coupled);
            EXPECT_EQ(coupled.broken, 0u);
            if (r.scene.alpha > 0.0) { // the paths unique: each identified better, and more echo cancelled by 30 s
                EXPECT_LE(coupled.path0, diagonal.path0 - 3.0);
                EXPECT_LE(coupled.path1, diagonal.path1 - 3.0);
                EXPECT_GE(least_in(coupled.suppression, 50), least_in(diagonal.suppression, 50) + 5.0);
            }
            else { // not unique: neither form identifies them, the coupled form back sooner after the move
                EXPECT_GT(coupled.path0, -8.0);
                EXPECT_GT(coupled.path1, -8.0);
                EXPECT_GE(least_in(coupled.suppression, 20, 30), 45.0);
                EXPECT_LT(back_after_move(coupled.suppression), back_after_move(diagonal.suppression));
            }
            if (r.scene.alpha >= 0.5) {
                const bool white = r.scene.a == talker::white;
                EXPECT_LE(coupled.path0, white ? -44.0 : -32.0);
                EXPECT_LE(coupled.path1, white ? -44.0 : -32.0);
                EXPECT_GE(coupled.suppression.at(30), white ? 40.0 : 25.0);
                EXPECT_GE(least_in(coupled.suppression, 50), white ? 60.0 : 52.0);
            }
        }
    }


    // @relation(CAT-CANCELLER-063, CAT-CANCELLER-066, scope=function)
    TEST(canceller_coupled, TwoFarEnds) {
        struct row {
            const char* name;
            far_end     scene;
            bool        novelty;
            bool        guard;
        };
        const row rows[] = {
            {"the preset, the held note first", {talker::held, talker::speech, false, 0.0}, true, true},
            {"the preset, speech first", {talker::speech, talker::held, false, 0.0}, true, true},
            {"the discount alone, the held note first", {talker::held, talker::speech, false, 0.0}, true, false},
            {"the discount alone, speech first", {talker::speech, talker::held, false, 0.0}, true, false},
            {"neither, the held note first", {talker::held, talker::speech, false, 0.0}, false, false},
            {"neither, speech first", {talker::speech, talker::held, false, 0.0}, false, false},
        };
        for (const row& r : rows) {
            SCOPED_TRACE(r.name);
            const far_end_result diagonal = run_far_end<catenae::kalman>(r.scene, r.novelty, r.guard);
            const far_end_result coupled  = run_far_end<catenae::coupled_kalman>(r.scene, r.novelty, r.guard);
            print_far_end("diagonal", r.name, diagonal);
            print_far_end("coupled", r.name, coupled);
            EXPECT_EQ(coupled.broken, 0u);
            const bool   held_first = r.scene.a == talker::held;
            const double speech_d   = held_first ? diagonal.path1 : diagonal.path0;
            const double speech_c   = held_first ? coupled.path1 : coupled.path0;
            EXPECT_LE(speech_c, speech_d + (r.novelty && !r.guard ? 2.0 : 0.5));
            EXPECT_NEAR(least_in(coupled.suppression, 50), least_in(diagonal.suppression, 50), 2.0);
        }
    }


    /// The scene of alike references: open loop, both references the one source and the microphone
    /// that source through two paths summed, with near-end noise at `noise`; how many hops' residual
    /// was not finite, the bins past their holds, and the misalignment of the paths' sum at the end.
    struct alike_result {
        std::size_t not_finite = 0;
        std::size_t broken     = 0;
        double      sum        = 0.0;
    };

    /// White noise, or the references battery's speech.
    template <typename S, typename Core, std::size_t Hop, std::size_t Parts>
    alike_result run_alike(unsigned seed, bool feedback, double rate, double seconds, std::size_t length,
                           double noise) {
        using stage_t      = catenae::canceller<S, 2, 1, Hop, Parts, Core>;
        const auto    spec = feedback ? stage_t::spec_type::feedback(static_cast<S>(rate), Hop)
                                      : stage_t::spec_type::echo(static_cast<S>(rate));
        const stage_t c    = stage_t::from_spec(spec).value();
        auto          st   = std::make_unique<typename stage_t::state>();
        auto          ws   = std::make_unique<typename stage_t::workspace>();
        c.reset(*st);
        const std::vector<double> h0 = cn::random_decaying_rir<double>(length, 70 + 2 * seed);
        const std::vector<double> h1 = cn::random_decaying_rir<double>(length, 71 + 2 * seed);
        fir                       p0(h0);
        fir                       p1(h1);
        source                    x(feedback ? talker::white : talker::speech, 17 + seed);
        std::mt19937              gen(40 + seed);
        cn::normal<double>        nd(0.0, 1.0);
        std::vector<S>            in(3 * Hop);
        std::vector<S>            out(4 * Hop);
        alike_result              res;
        const auto                hops = static_cast<std::size_t>(seconds * rate / static_cast<double>(Hop));
        for (std::size_t b = 0; b < hops; ++b) {
            for (std::size_t i = 0; i < Hop; ++i) {
                const double v = x.next();
                in[3 * i]      = static_cast<S>(v);
                in[3 * i + 1]  = static_cast<S>(v);
                in[3 * i + 2]  = static_cast<S>(p0.step(v) + p1.step(v) + noise * nd(gen));
            }
            c.run(*st, *ws, catenae::span<const S>(in.data(), in.size()), catenae::span<S>(out.data(), out.size()));
            bool bad = false;
            for (std::size_t i = 0; i < Hop; ++i) {
                bad = bad || !std::isfinite(out[4 * i + 2]);
            }
            res.not_finite += bad ? 1 : 0;
            res.broken += broken<S, Hop, Parts>(*st, std::is_same<Core, catenae::coupled_kalman>::value);
        }
        std::vector<S> t0(Hop * Parts);
        std::vector<S> t1(Hop * Parts);
        stage_t::path(*st, *ws, 0, 0, catenae::span<S>(t0.data(), t0.size()));
        stage_t::path(*st, *ws, 0, 1, catenae::span<S>(t1.data(), t1.size()));
        std::vector<double> truth(length);
        std::vector<double> sum(t0.size());
        for (std::size_t i = 0; i < length; ++i) {
            truth[i] = h0[i] + h1[i];
        }
        for (std::size_t i = 0; i < t0.size(); ++i) {
            sum[i] = static_cast<double>(t0[i]) + static_cast<double>(t1[i]);
        }
        res.sum = cn::misalignment_db(truth, sum);
        return res;
    }


    // @relation(CAT-CANCELLER-062, CAT-CANCELLER-063, CAT-CANCELLER-064, scope=function)
    TEST(canceller_coupled, AlikeReferencesInFloat) {
        for (unsigned seed = 0; seed < 6; ++seed) {
            const alike_result rows[] = {
                run_alike<float, catenae::coupled_kalman, 64, 16>(seed, true, 48000.0, 20.0, 64, 0.0),
                run_alike<float, catenae::coupled_kalman, 64, 16>(seed, true, 48000.0, 20.0, 64, 1e-4),
                run_alike<float, catenae::coupled_kalman, 64, 16>(seed, true, 48000.0, 20.0, 1024, 0.0),
                run_alike<float, catenae::coupled_kalman, 128, 8>(seed, false, 16000.0, 30.0, 128, 0.0),
                run_alike<float, catenae::coupled_kalman, 128, 8>(seed, false, 16000.0, 30.0, 128, 1e-4),
            };
            // With no near-end noise the first row's last decibels are the rounding's: over vDSP's
            // transforms, whose bits are not the library's own, seed 1 ends at -75.1 dB where over the
            // library's own it ends at -92.8, so its bound stands above both.
            const char*  names[] = {"feedback, paths 64, noise 0", "feedback, paths 64, noise 1e-4",
                                    "feedback, paths 1024, noise 0", "echo, paths 128, noise 0",
                                    "echo, paths 128, noise 1e-4"};
            const double bound[] = {-60.0, -50.0, -110.0, -110.0, -50.0};
            for (std::size_t i = 0; i < 5; ++i) {
                std::printf("[ coupled ] alike, float, %s, seed %u: %u hops not finite, %u bins past their holds, "
                            "the sum's misalignment %.1f dB\n",
                            names[i], seed, static_cast<unsigned>(rows[i].not_finite),
                            static_cast<unsigned>(rows[i].broken), rows[i].sum);
                EXPECT_EQ(rows[i].not_finite, 0u);
                EXPECT_EQ(rows[i].broken, 0u);
                EXPECT_LE(rows[i].sum, bound[i]) << names[i] << ", seed " << seed;
            }
            std::fflush(stdout);
        }
    }

#endif

} // namespace
