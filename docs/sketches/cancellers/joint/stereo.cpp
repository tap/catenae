// The joint update open loop, for the echo side's stereo far end (the design's O6): a Kalman
// canceller of two references and one microphone, the echo preset in float at 16 kHz, a hop of 128
// frames and eight partitions (or, under CATENAE_EXPLORE_CORE_NLMS, the NLMS core at its defaults
// there, its normalizer summed, each reference's own or coupled, smoothed or floored), as
// tests/test_canceller_references.cpp runs it (CAT-CANCELLER-053 to 055). One talker through two
// far-room paths of 96 taps, who moves at 15 s, with the references as they are and through
// Benesty, Morgan and Sondhi's half-wave nonlinearity at a factor alpha, x0 + alpha (x0 + |x0|) / 2
// and x1 + alpha (x1 - |x1|) / 2 (IEEE Trans. Speech Audio Process. 6(2), 1998); and the battery's
// two talkers, a held note on one reference and speech on the other, under the preset and with the
// discount alone. Built by run.sh against the library and against joint.patch's copy; it prints
// each path's misalignment at 15 s and at 30 s, the suppression around the move and the rescues'
// lifts, a "[ joint ]" line, and each preset's state and workspace in bytes. Throwaway evidence:
// nothing in the library builds on it.
//
// Copyright 2026 Timothy Place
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

namespace cn = catenae_test::cancellers;

namespace {

#if defined(CATENAE_EXPLORE_CORE_NLMS) && defined(CATENAE_EXPLORE_NLMS_COUPLED) && defined(CATENAE_EXPLORE_NLMS_FLOORED)
    constexpr const char* k_arm = "nlms, coupled, floored";
#elif defined(CATENAE_EXPLORE_CORE_NLMS) && defined(CATENAE_EXPLORE_NLMS_COUPLED) && defined(CATENAE_EXPLORE_NLMS_SMOOTHED)
    constexpr const char* k_arm = "nlms, coupled, smoothed";
#elif defined(CATENAE_EXPLORE_CORE_NLMS) && defined(CATENAE_EXPLORE_NLMS_OWN) && defined(CATENAE_EXPLORE_NLMS_SMOOTHED)
    constexpr const char* k_arm = "nlms, own power, smoothed";
#elif defined(CATENAE_EXPLORE_CORE_NLMS) && defined(CATENAE_EXPLORE_NLMS_COUPLED)
    constexpr const char* k_arm = "nlms, coupled";
#elif defined(CATENAE_EXPLORE_CORE_NLMS) && defined(CATENAE_EXPLORE_NLMS_OWN)
    constexpr const char* k_arm = "nlms, own power";
#elif defined(CATENAE_EXPLORE_CORE_NLMS)
    constexpr const char* k_arm = "nlms";
#elif defined(CATENAE_EXPLORE_JOINT_FULL_PROCESS)
    constexpr const char* k_arm = "joint, full process noise";
#elif defined(CATENAE_EXPLORE_JOINT_CLAMP)
    constexpr const char* k_arm = "joint, clamped";
#elif defined(CATENAE_EXPLORE_JOINT)
    constexpr const char* k_arm = "joint";
#else
    constexpr const char* k_arm = "diagonal";
#endif

    constexpr std::size_t k_hop  = 128;
    constexpr std::size_t parts  = 8;
    constexpr std::size_t taps   = k_hop * parts;
    constexpr double      k_rate = 16000.0;
#if defined(CATENAE_EXPLORE_CORE_NLMS)
    using core_t = catenae::nlms;
#else
    using core_t = catenae::kalman;
#endif
    using stage_t = catenae::canceller<float, 2, 1, k_hop, parts, core_t>;

    enum class talker { speech, held, white };

    // The battery's talkers (test_canceller_references.cpp).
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

    struct scene {
        const char* name;
        talker      a;
        talker      b;
        bool        stereo;
        double      alpha;
        bool        novelty;
        bool        guard;
    };

    struct result {
        double              p0_mid = 0.0;
        double              p1_mid = 0.0;
        double              p0_end = 0.0;
        double              p1_end = 0.0;
        std::uint32_t       rescues = 0;
        bool                latched = false;
        std::vector<double> suppression; // each half second
    };

    result run(const scene& s) {
#if defined(CATENAE_EXPLORE_CORE_NLMS)
        const auto spec = stage_t::spec_type::defaults(static_cast<float>(k_rate));
#else
        auto spec = stage_t::spec_type::echo(static_cast<float>(k_rate));
        if (!s.novelty) {
            spec = spec.with_novelty_smoothing(0.0f);
        }
        if (!s.guard) {
            spec = spec.with_narrowband_guard(0.0f);
        }
#endif
        const stage_t                     c = stage_t::from_spec(spec).value();
        auto                              st = std::make_unique<stage_t::state>();
        auto                              ws = std::make_unique<stage_t::workspace>();
        c.reset(*st);
        std::vector<float>        in(3 * k_hop);
        std::vector<float>        out(4 * k_hop);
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
        std::array<double, k_hop> echo{};
        std::array<double, k_hop> y{};
        const auto                hops = static_cast<std::size_t>(30.0 * k_rate / static_cast<double>(k_hop));
        const auto                move = static_cast<std::size_t>(15.0 * k_rate / static_cast<double>(k_hop));
        const auto                half = static_cast<std::size_t>(0.5 * k_rate / static_cast<double>(k_hop));
        double                    echo_sum = 0.0;
        double                    left_sum = 0.0;
        result                    res;
        const auto                path = [&](std::size_t r) {
            std::vector<float> t(taps);
            stage_t::path(*st, *ws, 0, r, catenae::span<float>(t.data(), t.size()));
            return t;
        };
        for (std::size_t blk = 0; blk < hops; ++blk) {
            if (blk == move) {
                res.p0_mid = cn::misalignment_db(f0, path(0));
                res.p1_mid = cn::misalignment_db(f1, path(1));
                if (s.stereo) {
                    g1 = fir(unit(cn::random_decaying_rir<double>(96, 43)));
                }
            }
            for (std::size_t i = 0; i < k_hop; ++i) {
                double x0 = 0.0;
                double x1 = 0.0;
                if (s.stereo) {
                    const double va = a.next();
                    x0              = g0.step(va) + 1e-3 * noise(noise_gen);
                    x1              = g1.step(va) + 1e-3 * noise(noise_gen);
                }
                else {
                    x0 = a.next();
                    x1 = b.next();
                }
                x0 += s.alpha * 0.5 * (x0 + std::fabs(x0));
                x1 += s.alpha * 0.5 * (x1 - std::fabs(x1));
                in[3 * i]     = static_cast<float>(x0);
                in[3 * i + 1] = static_cast<float>(x1);
                echo[i]       = p0.step(x0) + p1.step(x1);
                y[i]          = echo[i] + 1e-4 * noise(noise_gen);
                in[3 * i + 2] = static_cast<float>(y[i]);
            }
            c.run(*st, *ws, catenae::span<const float>(in.data(), in.size()),
                  catenae::span<float>(out.data(), out.size()));
            for (std::size_t i = 0; i < k_hop; ++i) {
                const double left = static_cast<double>(out[4 * i + 2]) - (y[i] - echo[i]);
                echo_sum += echo[i] * echo[i];
                left_sum += left * left;
            }
            if ((blk + 1) % half == 0) {
                res.suppression.push_back(10.0 * std::log10(echo_sum / (left_sum + 1e-300)));
                echo_sum = 0.0;
                left_sum = 0.0;
            }
        }
        res.p0_end = cn::misalignment_db(f0, path(0));
        res.p1_end = cn::misalignment_db(f1, path(1));
        const auto reading = stage_t::reading(*st);
        res.rescues        = reading.microphones[0].rescues;
        res.latched        = reading.microphones[0].latched;
        return res;
    }

    void print(const scene& s, const result& r) {
        const auto least = [&](std::size_t from, std::size_t to) {
            return *std::min_element(r.suppression.begin() + static_cast<std::ptrdiff_t>(from),
                                     r.suppression.begin() + static_cast<std::ptrdiff_t>(to));
        };
        std::printf("[ joint ] %s, %s: paths at 15 s %.1f %.1f dB, at 30 s %.1f %.1f; suppression, least over "
                    "10-15 s %.0f dB, after the move %.0f, least over 25-30 s %.0f; lifts %u, %s; per 0.5 s:",
                    k_arm, s.name, r.p0_mid, r.p1_mid, r.p0_end, r.p1_end, least(20, 30), r.suppression.at(30),
                    least(50, 60), static_cast<unsigned>(r.rescues), r.latched ? "latched" : "not latched");
        for (const double v : r.suppression) {
            std::printf(" %.0f", v);
        }
        std::printf("\n");
#if defined(CATENAE_EXPLORE_JOINT_CHECKS)
        std::printf("[ joint ] %s, %s: covariances past the product of their variances: %llu of %llu\n", k_arm,
                    s.name, catenae::detail::joint_breaks.exchange(0), catenae::detail::joint_checks.exchange(0));
#endif
        std::fflush(stdout);
    }

    TEST(joint, StereoFarEnd) {
        const scene scenes[] = {
            {"one talker's speech, two far-room paths", talker::speech, talker::speech, true, 0.0, true, true},
            {"white noise, two far-room paths", talker::white, talker::white, true, 0.0, true, true},
            {"one talker's speech, two far-room paths, half-wave 0.1", talker::speech, talker::speech, true, 0.1, true,
             true},
            {"one talker's speech, two far-room paths, half-wave 0.2", talker::speech, talker::speech, true, 0.2, true,
             true},
            {"one talker's speech, two far-room paths, half-wave 0.3", talker::speech, talker::speech, true, 0.3, true,
             true},
            {"one talker's speech, two far-room paths, half-wave 0.5", talker::speech, talker::speech, true, 0.5, true,
             true},
            {"white noise, two far-room paths, half-wave 0.5", talker::white, talker::white, true, 0.5, true, true},
        };
        for (const scene& s : scenes) {
            print(s, run(s));
        }
    }

    template <typename S, std::size_t Refs>
    using feedback_t = catenae::canceller<S, Refs, 1, 64, 16, core_t,
                                          catenae::speech_prewhitening<S, 16, 400, 1024>, catenae::no_guard, 0>;
    template <typename S, std::size_t Refs>
    using echo_t = catenae::canceller<S, Refs, 1, 128, 8, core_t>;

    // Each preset's state and workspace in bytes, at one reference and at two.
    TEST(joint, Sizes) {
        std::printf("[ joint ] %s, the state and workspace in bytes, float: the echo preset %zu and %zu at one "
                    "reference, %zu and %zu at two; the feedback preset %zu and %zu, %zu and %zu; double: the echo "
                    "preset %zu and %zu, %zu and %zu; the feedback preset %zu and %zu, %zu and %zu\n",
                    k_arm, sizeof(echo_t<float, 1>::state), sizeof(echo_t<float, 1>::workspace),
                    sizeof(echo_t<float, 2>::state), sizeof(echo_t<float, 2>::workspace),
                    sizeof(feedback_t<float, 1>::state), sizeof(feedback_t<float, 1>::workspace),
                    sizeof(feedback_t<float, 2>::state), sizeof(feedback_t<float, 2>::workspace),
                    sizeof(echo_t<double, 1>::state), sizeof(echo_t<double, 1>::workspace),
                    sizeof(echo_t<double, 2>::state), sizeof(echo_t<double, 2>::workspace),
                    sizeof(feedback_t<double, 1>::state), sizeof(feedback_t<double, 1>::workspace),
                    sizeof(feedback_t<double, 2>::state), sizeof(feedback_t<double, 2>::workspace));
    }

    TEST(joint, TwoTalkers) {
        const scene scenes[] = {
            {"held note + speech", talker::held, talker::speech, false, 0.0, true, true},
            {"speech + held note", talker::speech, talker::held, false, 0.0, true, true},
            {"held note + speech, the discount alone", talker::held, talker::speech, false, 0.0, true, false},
            {"speech + held note, the discount alone", talker::speech, talker::held, false, 0.0, true, false},
            {"held note + speech, neither statistic", talker::held, talker::speech, false, 0.0, false, false},
        };
        for (const scene& s : scenes) {
#if defined(CATENAE_EXPLORE_CORE_NLMS)
            if (!s.novelty || !s.guard) { // the Kalman core's statistics; the NLMS core has neither
                continue;
            }
#endif
            print(s, run(s));
        }
    }

} // namespace
