/// @file test_feedback_pauses.cpp
/// @brief A talker who pauses in the closed loop: each core at its feedback preset, which leaves
/// its protection against a jump in the near end off, and each with it on.
//
// Copyright 2026 Timothy Place
//
// The scene is the sketch docs/sketches/cancellers/pauses/'s (its run.sh prints the table over three
// rooms, two gains and the scene without gaps or without the floor), here at one room and one gain:
// one microphone at 48 kHz in hops of 64 frames, a room of 1100 frames whose direct path is 192
// frames late through the loudspeaker's band, feedback_loop's delay of 95 frames past a hop, the
// residual at 20 dB under the room's limit as the forward path, for 8 s; a white talker at
// -26 dBFS RMS in syllables of 250 ms and gaps of 150 ms, or without the gaps, and a microphone
// noise floor at -70 dBFS RMS. A run's figure is the feed's power over its last 3 s against the
// talker's at the gain, near 0 dB where the loop holds. On the hosts alone: five runs of 8 s.

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>

#include <gtest/gtest.h>

#include "catenae/canceller.h"
#include "catenae/chain.h"
#include "catenae/feedback_loop.h"
#include "catenae/mix.h"

#if !defined(CATENAE_TEST_EMULATED)

namespace {

    constexpr std::size_t k_hop  = 64;
    constexpr std::size_t k_rate = 48000;
    constexpr std::size_t k_room = 1100;
    constexpr double      k_pi   = 3.14159265358979323846;

    using speech  = catenae::speech_prewhitening<float, 16, 400, 1024>;
    using forward = catenae::mix<float, 3, 1>;
    using kalman  = catenae::canceller<float, 1, 1, k_hop, 16, catenae::kalman, speech>;
    using nlms    = catenae::canceller<float, 1, 1, k_hop, 16, catenae::nlms, speech>;

    /// A portable draw, uniform over [-1, 1).
    struct draw {
        std::uint32_t seed;

        float operator()() {
            seed = seed * 1664525u + 1013904223u;
            return static_cast<float>(seed >> 8) / 8388608.0f - 1.0f;
        }
    };

    /// The room of seed 5, a tail falling 60 dB over 908 frames after its direct path, of unit
    /// energy, through the loudspeaker's band: an 80 Hz high-pass of order 2 and a 16 kHz low-pass
    /// of order 4, Butterworth's by the bilinear transform.
    std::array<float, k_room> make_room() {
        std::array<double, k_room> x{};
        draw                       d{5u};
        double                     energy = 0.0;
        for (std::size_t n = 192; n < k_room; ++n) {
            x[n] = std::exp(-6.9 * static_cast<double>(n - 192) / static_cast<double>(k_room - 192))
                   * static_cast<double>(d());
            energy += x[n] * x[n];
        }
        for (double& v : x) {
            v /= std::sqrt(energy);
        }
        const auto section = [](double corner, double q, bool high) {
            const double k    = std::tan(k_pi * corner / static_cast<double>(k_rate));
            const double norm = 1.0 / (1.0 + k / q + k * k);
            const double b0   = high ? norm : k * k * norm;
            return std::array<double, 5>{b0, high ? -2.0 * b0 : 2.0 * b0, b0, 2.0 * (k * k - 1.0) * norm,
                                         (1.0 - k / q + k * k) * norm};
        };
        const std::array<std::array<double, 5>, 3> band{
            section(80.0, 1.0 / std::sqrt(2.0), true), section(16000.0, 1.0 / (2.0 * std::cos(k_pi / 8.0)), false),
            section(16000.0, 1.0 / (2.0 * std::cos(3.0 * k_pi / 8.0)), false)};
        for (const auto& c : band) {
            double z1 = 0.0;
            double z2 = 0.0;
            for (double& v : x) {
                const double in  = v;
                const double out = c[0] * in + z1;
                z1               = c[1] * in - c[3] * out + z2;
                z2               = c[2] * in - c[4] * out;
                v                = out;
            }
        }
        std::array<float, k_room> h{};
        for (std::size_t n = 0; n < k_room; ++n) {
            h[n] = static_cast<float>(x[n]);
        }
        return h;
    }

    /// The room's largest gain over 8192 frequencies to Nyquist, in dB.
    double peak_db(const std::array<float, k_room>& h) {
        double peak = 0.0;
        for (std::size_t i = 0; i < 8192; ++i) {
            const double w  = k_pi * (static_cast<double>(i) + 0.5) / 8192.0;
            double       re = 0.0;
            double       im = 0.0;
            for (std::size_t n = 0; n < k_room; ++n) {
                re += static_cast<double>(h[n]) * std::cos(w * static_cast<double>(n));
                im -= static_cast<double>(h[n]) * std::sin(w * static_cast<double>(n));
            }
            peak = std::fmax(peak, re * re + im * im);
        }
        return 10.0 * std::log10(peak);
    }

    /// The loop around `canceller` for 8 s at 20 dB under the room's limit: the feed over its last
    /// 3 s against the talker's at the gain, in dB, or a value not a number where the feed was not
    /// finite.
    template <typename C>
    double held_db(const C& canceller, bool gaps) {
        using loop_t = catenae::feedback_loop<C, forward, 512>;
        typename loop_t::design_type d{};
        d.delay          = 95;
        d.closed         = true;
        const auto  room = make_room();
        const float gain = static_cast<float>(std::pow(10.0, (-20.0 - peak_db(room)) / 20.0));
        auto        chain =
            catenae::chain(loop_t{d, canceller, forward{catenae::mix_design<float, 3, 1>{{0.0f, gain, 0.0f}, 0u}}});
        auto mem = std::make_unique<catenae::memory_of<decltype(chain)>>();
        chain.reset(mem->state);
        draw                      voice{2u};
        draw                      hiss{13u};
        std::array<float, k_room> fed{};
        std::array<float, k_hop>  in{};
        std::array<float, k_hop>  feed{};
        std::array<float, k_hop>  source{};
        double                    feed_power   = 0.0;
        double                    source_power = 0.0;
        bool                      finite       = true;
        for (std::size_t call = 0; call < 8 * k_rate / k_hop; ++call) {
            for (std::size_t f = 0; f < k_hop; ++f) {
                const std::size_t n = call * k_hop + f;
                const bool on = !gaps || std::fmod(static_cast<double>(n) / static_cast<double>(k_rate), 0.4) < 0.25;
                source[f]     = on ? 0.05f * 1.732f * voice() : 0.0f;
                float echo    = 0.0f;
                for (std::size_t k = 192; k < k_room; ++k) {
                    echo += room[k] * fed[(n + k_room - k) % k_room];
                }
                in[f] = source[f] + echo + 0.000548f * hiss();
            }
            const auto& microphone = in;
            chain.process(*mem, microphone, feed);
            for (std::size_t f = 0; f < k_hop; ++f) {
                fed[(call * k_hop + f) % k_room] = feed[f];
                finite                           = finite && std::isfinite(feed[f]);
                if (call * k_hop >= 5 * k_rate) {
                    feed_power += static_cast<double>(feed[f]) * static_cast<double>(feed[f]);
                    source_power += static_cast<double>(gain * source[f]) * static_cast<double>(gain * source[f]);
                }
            }
        }
        return finite ? 10.0 * std::log10(feed_power / source_power) : std::nan("");
    }

    kalman kalman_at(float transient_floor) {
        return *kalman::from_spec(kalman::spec_type::feedback(48000.0f, k_hop).with_transient_floor(transient_floor));
    }

    nlms nlms_with(bool gated) {
        auto spec = nlms::spec_type::feedback(48000.0f, k_hop);
        if (gated) {
            spec = spec.with_ipc_step_scaling(true).with_transient_freeze_ratio(4.0f);
        }
        return *nlms::from_spec(spec);
    }

    // At the preset the Kalman core diverges where the talker pauses into the microphone's floor,
    // +68.7 dB, and holds where the talker does not pause, +0.0; its transient floor at 4 holds the
    // pauses, +0.0. The NLMS core at its preset overflows, and with its IPC step scaling and its
    // transient gate at 4 holds, +0.4. The battery holds a divergence past 20 dB and a hold under 1.
    // @relation(CAT-FEEDBACK-LOOP-023, scope=function)
    TEST(feedback_pauses, ThePresetsDivergeOnPausesAndTheirProtectionHolds) {
        const double kalman_preset   = held_db(kalman_at(0.0f), true);
        const double kalman_unpaused = held_db(kalman_at(0.0f), false);
        const double kalman_floored  = held_db(kalman_at(4.0f), true);
        const double nlms_preset     = held_db(nlms_with(false), true);
        const double nlms_gated      = held_db(nlms_with(true), true);
        std::printf("[ feedback pauses ] kalman preset %+.1f dB, without the gaps %+.1f, floor 4 %+.1f; "
                    "nlms preset %+.1f, gated 4 %+.1f\n",
                    kalman_preset, kalman_unpaused, kalman_floored, nlms_preset, nlms_gated);
        EXPECT_GT(kalman_preset, 20.0);
        EXPECT_LT(std::fabs(kalman_unpaused), 1.0);
        EXPECT_LT(std::fabs(kalman_floored), 1.0);
        EXPECT_TRUE(std::isnan(nlms_preset) || nlms_preset > 20.0);
        EXPECT_LT(std::fabs(nlms_gated), 1.0);
    }

} // namespace

#endif
