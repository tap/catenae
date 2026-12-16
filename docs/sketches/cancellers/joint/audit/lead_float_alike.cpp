// The audit's lead check of the joint form in float (docs/audits/2026-12-16-joint-update-design.md,
// finding 13): two references alike, open loop, the microphone the one source through two paths
// summed, as the numerics reviewer's scene has it, with this program's own source and paths, over
// six seed sets. The feedback preset at 48 kHz, a hop of 64 and 16 partitions, a white source through
// paths of 64 taps, 20 s; the echo preset at 16 kHz, a hop of 128 and eight partitions, the stereo
// driver's talker through paths of 128 taps, 30 s; each with no near-end noise and with noise at 1e-4,
// in float and in double; and the feedback preset's paths of 1024 taps, the filter's length, as the
// control. Each prints the covariances counted past the product of their variances (the joint arms),
// the first hop whose residual is not finite and how many are not, and the misalignment of the paths'
// sum at the end.
// Built by audit/run.sh against the library, against joint.patch's copy counting, against it holding
// each covariance to that product, holding the innovation's power to its floor (lead_floor.patch),
// and doing both. Throwaway evidence: nothing in the library builds on it.
//
// Copyright 2026 Timothy Place
// Arms: diagonal joint_checks joint_clamp joint_floor joint_floor_clamp
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <memory>
#include <random>
#include <vector>

#include <gtest/gtest.h>

#include "cancellers/echo_scenario.h"
#include "cancellers/rooms.h"
#include "catenae/canceller.h"

namespace cn = catenae_test::cancellers;

namespace {

#if defined(CATENAE_EXPLORE_JOINT_CLAMP) && defined(CATENAE_EXPLORE_JOINT_FLOOR)
    constexpr const char* k_arm = "floor_clamp";
#elif defined(CATENAE_EXPLORE_JOINT_FLOOR)
    constexpr const char* k_arm = "joint_floor";
#elif defined(CATENAE_EXPLORE_JOINT_CLAMP)
    constexpr const char* k_arm = "joint_clamp";
#elif defined(CATENAE_EXPLORE_JOINT)
    constexpr const char* k_arm = "joint";
#else
    constexpr const char* k_arm = "diagonal";
#endif

    // White noise, or the stereo driver's talker: white noise through two resonances.
    class source {
      public:
        source(unsigned seed, bool coloured)
        : m_gen(seed)
        , m_coloured(coloured) {}

        double next() {
            double w = m_dist(m_gen);
            if (!m_coloured) {
                return w;
            }
            constexpr double pi   = 3.14159265358979323846;
            const double     a1[] = {-2.0 * 0.97 * std::cos(0.03 * 2.0 * pi * 3.0), 0.97 * 0.97};
            const double     a2[] = {-2.0 * 0.95 * std::cos(0.11 * 2.0 * pi * 3.0), 0.95 * 0.95};
            w                     = w - a1[0] * m_s1[0] - a1[1] * m_s1[1];
            m_s1[1]               = m_s1[0];
            m_s1[0]               = w;
            w                     = w - a2[0] * m_s2[0] - a2[1] * m_s2[1];
            m_s2[1]               = m_s2[0];
            m_s2[0]               = w;
            return 0.1 * w;
        }

      private:
        std::mt19937       m_gen;
        cn::normal<double> m_dist{0.0, 1.0};
        bool               m_coloured;
        double             m_s1[2] = {0.0, 0.0};
        double             m_s2[2] = {0.0, 0.0};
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

    template <typename S, std::size_t Hop, std::size_t Parts>
    void scene(const char* name, unsigned seed, bool feedback, double rate, double seconds, std::size_t taps,
               double noise, bool coloured) {
        using stage_t   = catenae::canceller<S, 2, 1, Hop, Parts, catenae::kalman>;
        const auto spec = feedback ? stage_t::spec_type::feedback(static_cast<S>(rate), Hop)
                                   : stage_t::spec_type::echo(static_cast<S>(rate));
        const stage_t c  = stage_t::from_spec(spec).value();
        auto          st = std::make_unique<typename stage_t::state>();
        auto          ws = std::make_unique<typename stage_t::workspace>();
        c.reset(*st);
        const std::vector<double> h0 = cn::random_decaying_rir<double>(taps, 70 + 2 * seed);
        const std::vector<double> h1 = cn::random_decaying_rir<double>(taps, 71 + 2 * seed);
        fir                       p0(h0);
        fir                       p1(h1);
        source                    x(17 + seed, coloured);
        std::mt19937              gen(40 + seed);
        cn::normal<double>        nd(0.0, 1.0);
        std::vector<S>            in(3 * Hop);
        std::vector<S>            out(4 * Hop);
#if defined(CATENAE_EXPLORE_JOINT)
        catenae::detail::joint_breaks = 0;
        catenae::detail::joint_checks = 0;
#endif
        const auto  hops      = static_cast<std::size_t>(seconds * rate / static_cast<double>(Hop));
        std::size_t first_bad = 0;
        std::size_t bad_hops  = 0;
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
                bad = bad || !std::isfinite(static_cast<double>(out[4 * i + 2]));
            }
            if (bad) {
                first_bad = bad_hops == 0 ? b : first_bad;
                ++bad_hops;
            }
        }
        std::vector<S> t0(Hop * Parts);
        std::vector<S> t1(Hop * Parts);
        stage_t::path(*st, *ws, 0, 0, catenae::span<S>(t0.data(), t0.size()));
        stage_t::path(*st, *ws, 0, 1, catenae::span<S>(t1.data(), t1.size()));
        std::vector<double> truth(taps);
        std::vector<double> sum(t0.size());
        for (std::size_t i = 0; i < taps; ++i) {
            truth[i] = h0[i] + h1[i];
        }
        for (std::size_t i = 0; i < t0.size(); ++i) {
            sum[i] = static_cast<double>(t0[i]) + static_cast<double>(t1[i]);
        }
        const double mis = cn::misalignment_db(truth, sum);
        std::printf("[ lead ] %-11s %-6s %-30s seed %u", k_arm, sizeof(S) == 4 ? "float" : "double", name, seed);
#if defined(CATENAE_EXPLORE_JOINT)
        std::printf(" breaks %7llu of %9llu,", catenae::detail::joint_breaks.load(),
                    catenae::detail::joint_checks.load());
#endif
        if (bad_hops != 0) {
            std::printf(" not finite from %.2f s, %zu of %zu hops,", static_cast<double>(first_bad * Hop) / rate,
                        bad_hops, hops);
        } else {
            std::printf(" finite,");
        }
        if (std::isfinite(mis)) {
            std::printf(" sum's misalignment %.1f dB\n", mis);
        } else {
            std::printf(" sum's misalignment not finite\n");
        }
        std::fflush(stdout);
    }

} // namespace


TEST(lead, FloatAlike) {
    for (unsigned seed = 0; seed < 6; ++seed) {
        scene<float, 64, 16>("feedback, paths 64, noise 0", seed, true, 48000.0, 20.0, 64, 0.0, false);
        scene<double, 64, 16>("feedback, paths 64, noise 0", seed, true, 48000.0, 20.0, 64, 0.0, false);
        scene<float, 64, 16>("feedback, paths 64, noise 1e-4", seed, true, 48000.0, 20.0, 64, 1e-4, false);
        scene<double, 64, 16>("feedback, paths 64, noise 1e-4", seed, true, 48000.0, 20.0, 64, 1e-4, false);
        scene<float, 64, 16>("feedback, paths 1024, noise 0", seed, true, 48000.0, 20.0, 1024, 0.0, false);
        scene<float, 128, 8>("echo, paths 128, noise 0", seed, false, 16000.0, 30.0, 128, 0.0, true);
        scene<double, 128, 8>("echo, paths 128, noise 0", seed, false, 16000.0, 30.0, 128, 0.0, true);
        scene<float, 128, 8>("echo, paths 128, noise 1e-4", seed, false, 16000.0, 30.0, 128, 1e-4, true);
        scene<double, 128, 8>("echo, paths 128, noise 1e-4", seed, false, 16000.0, 30.0, 128, 1e-4, true);
    }
}
