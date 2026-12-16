// The audit's lead check of the readings (docs/audits/2026-12-16-joint-update-design.md, finding
// 1): what a canceller of two references reports as its uncertainty, the howl guard's A', when the
// references are alike, against the diagonal form, and whether a guarded canceller then declares.
// Built by audit/run.sh against the library (the diagonal form) and against joint.patch's copy under
// CATENAE_EXPLORE_JOINT. Open loop, in float. The echo preset at 16 kHz, a hop of 128 and eight
// partitions: one talker's speech as both references (the second the first, or half of it), two
// talkers, and the battery's stereo far end (one talker through two far-room paths), each 30 s; it
// prints A' (the uncertainty in dB), each path's misalignment and the suppression over the last
// 5 s. Then the feedback preset at 48 kHz, a hop of 64 and 16 partitions behind the speech
// cascade, with the howl guard at its preset over the library's detector, both references the one
// talker: each 0.5 s, A', the guard's mode and whether it has declared. Throwaway evidence:
// nothing in the library builds on it.
//
// Copyright 2026 Timothy Place
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <memory>
#include <random>
#include <vector>

#include <gtest/gtest.h>

#include "cancellers/battery.h"
#include "cancellers/echo_scenario.h"
#include "cancellers/rooms.h"
#include "catenae/canceller.h"

namespace cn = catenae_test::cancellers;

namespace {

#if defined(CATENAE_EXPLORE_JOINT)
    constexpr const char* k_arm = "joint";
#else
    constexpr const char* k_arm = "diagonal";
#endif

    // The stereo driver's talker: white noise through two resonances.
    class talker {
      public:
        explicit talker(unsigned seed)
        : m_gen(seed) {}

        double next() {
            constexpr double pi   = 3.14159265358979323846;
            const double     a1[] = {-2.0 * 0.97 * std::cos(0.03 * 2.0 * pi * 3.0), 0.97 * 0.97};
            const double     a2[] = {-2.0 * 0.95 * std::cos(0.11 * 2.0 * pi * 3.0), 0.95 * 0.95};
            double           w    = m_dist(m_gen);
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

    double db(double v) {
        return 10.0 * std::log10(v);
    }

    enum class refs { same, half, two_talkers, stereo };

    const char* name(refs r) {
        switch (r) {
        case refs::same:
            return "both references one talker";
        case refs::half:
            return "the second reference half the first";
        case refs::two_talkers:
            return "two talkers";
        case refs::stereo:
            return "one talker through two far-room paths";
        }
        return "";
    }

    TEST(lead, EchoPresetReadings) {
        constexpr std::size_t hop   = 128;
        constexpr std::size_t parts = 8;
        constexpr double      rate  = 16000.0;
        using stage_t               = catenae::canceller<float, 2, 1, hop, parts, catenae::kalman>;
        for (const refs r : {refs::same, refs::half, refs::two_talkers, refs::stereo}) {
            const stage_t      c  = stage_t::from_spec(stage_t::spec_type::echo(static_cast<float>(rate))).value();
            auto               st = std::make_unique<stage_t::state>();
            auto               ws = std::make_unique<stage_t::workspace>();
            std::vector<float> in(3 * hop);
            std::vector<float> out(4 * hop);
            c.reset(*st);
            const std::vector<double> f0 = cn::random_decaying_rir<double>(hop * parts - 64, 31);
            const std::vector<double> f1 = cn::random_decaying_rir<double>(hop * parts - 64, 32);
            fir                       p0(f0);
            fir                       p1(f1);
            fir                       g0(unit(cn::random_decaying_rir<double>(96, 41)));
            fir                       g1(unit(cn::random_decaying_rir<double>(96, 42)));
            talker                    a(7);
            talker                    b(8);
            std::mt19937              noise_gen(9);
            cn::normal<double>        noise(0.0, 1.0);
            const auto                hops = static_cast<std::size_t>(30.0 * rate / static_cast<double>(hop));
            double                    echo_sum = 0.0;
            double                    left_sum = 0.0;
            std::vector<double>       echo(hop);
            std::vector<double>       y(hop);
            for (std::size_t blk = 0; blk < hops; ++blk) {
                for (std::size_t i = 0; i < hop; ++i) {
                    const double va = a.next();
                    double       x0 = va;
                    double       x1 = va;
                    if (r == refs::half) {
                        x1 = 0.5 * va;
                    }
                    else if (r == refs::two_talkers) {
                        x1 = b.next();
                    }
                    else if (r == refs::stereo) {
                        x0 = g0.step(va) + 1e-3 * noise(noise_gen);
                        x1 = g1.step(va) + 1e-3 * noise(noise_gen);
                    }
                    in[3 * i]     = static_cast<float>(x0);
                    in[3 * i + 1] = static_cast<float>(x1);
                    echo[i]       = p0.step(x0) + p1.step(x1);
                    y[i]          = echo[i] + 1e-4 * noise(noise_gen);
                    in[3 * i + 2] = static_cast<float>(y[i]);
                }
                c.run(*st, *ws, catenae::span<const float>(in.data(), in.size()),
                      catenae::span<float>(out.data(), out.size()));
                if (blk >= hops - static_cast<std::size_t>(5.0 * rate / static_cast<double>(hop))) {
                    for (std::size_t i = 0; i < hop; ++i) {
                        const double left = static_cast<double>(out[4 * i + 2]) - (y[i] - echo[i]);
                        echo_sum += echo[i] * echo[i];
                        left_sum += left * left;
                    }
                }
            }
            std::vector<float> t0(hop * parts);
            std::vector<float> t1(hop * parts);
            stage_t::path(*st, *ws, 0, 0, catenae::span<float>(t0.data(), t0.size()));
            stage_t::path(*st, *ws, 0, 1, catenae::span<float>(t1.data(), t1.size()));
            const auto reading = stage_t::reading(*st);
            std::printf("[ lead ] %s, the echo preset, %s: A' at 30 s %.1f dB; paths %.1f %.1f dB; suppression over "
                        "25-30 s %.1f dB\n",
                        k_arm, name(r), db(static_cast<double>(reading.microphones[0].uncertainty)),
                        cn::misalignment_db(f0, t0), cn::misalignment_db(f1, t1), db(echo_sum / left_sum));
        }
    }

    TEST(lead, GuardedFeedbackPreset) {
        constexpr std::size_t hop   = 64;
        constexpr std::size_t parts = 16;
        constexpr double      rate  = 48000.0;
        using guard_t               = catenae::howl_guard<float, 1>;
        using stage_t = catenae::canceller<float, 2, 1, hop, parts, catenae::kalman,
                                           catenae::speech_prewhitening<float, 16, 400, 1024>, guard_t>;
        const auto spec = stage_t::spec_type::feedback(static_cast<float>(rate), hop)
                              .with_guard(guard_t::spec_type::feedback(static_cast<float>(rate), hop));
        const stage_t             c  = stage_t::from_spec(spec).value();
        auto                      st = std::make_unique<stage_t::state>();
        auto                      ws = std::make_unique<stage_t::workspace>();
        std::vector<float>        in(3 * hop);
        std::vector<float>        out(4 * hop);
        const std::vector<double> f0 = cn::random_decaying_rir<double>(hop * parts - 64, 31);
        const std::vector<double> f1 = cn::random_decaying_rir<double>(hop * parts - 64, 32);
        fir                       p0(f0);
        fir                       p1(f1);
        talker                    a(7);
        std::mt19937              noise_gen(9);
        cn::normal<double>        noise(0.0, 1.0);
        c.reset(*st);
        const auto hops = static_cast<std::size_t>(30.0 * rate / static_cast<double>(hop));
        const auto half = static_cast<std::size_t>(0.5 * rate / static_cast<double>(hop));
        std::printf("[ lead ] %s, the feedback preset with the guard, both references one talker; per 0.5 s, A' dB "
                    "and the guard's mode (a arming, o open, d declared since reset):",
                    k_arm);
        for (std::size_t blk = 0; blk < hops; ++blk) {
            for (std::size_t i = 0; i < hop; ++i) {
                const double va = a.next();
                in[3 * i]       = static_cast<float>(va);
                in[3 * i + 1]   = static_cast<float>(va);
                in[3 * i + 2]   = static_cast<float>(p0.step(va) + p1.step(va) + 1e-4 * noise(noise_gen));
            }
            c.run(*st, *ws, catenae::span<const float>(in.data(), in.size()),
                  catenae::span<float>(out.data(), out.size()));
            if ((blk + 1) % half == 0) {
                const auto m = stage_t::reading(*st).microphones[0];
                std::printf(" %.1f%s%s", db(static_cast<double>(m.uncertainty)),
                            m.guard.mode == catenae::howl_guard_mode::arming ? "a" : "o", m.guard.declared ? "d" : "");
            }
        }
        const auto m = stage_t::reading(*st).microphones[0];
        std::printf("\n[ lead ] %s, the feedback preset with the guard: at 30 s A' %.1f dB, declared %d, unprotected "
                    "%d\n",
                    k_arm, db(static_cast<double>(m.uncertainty)), m.guard.declared ? 1 : 0,
                    m.guard.unprotected ? 1 : 0);
    }

} // namespace
