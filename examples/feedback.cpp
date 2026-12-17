/// @file feedback.cpp
/// @brief The loop of feedback.h in a callback of a hop: a talker into a microphone whose
/// loudspeaker feeds back through a room; a soundcheck below the room's limit whose thresholds the
/// host writes back, the system turned up past the limit and held there by the canceller, and the
/// guard cleared (guide: Feedback).
//
// Copyright 2026 Timothy Place

#include "feedback.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <type_traits>

#include "catenae/compiler.h"

namespace {

    constexpr std::size_t k_hop  = 64;
    constexpr std::size_t k_rate = 48000;

    // ANCHOR: memory
    /// The loop's configuration, a copy the host may change between calls, and its memory, static.
    std::remove_const_t<example::feedback_t> s_feedback = example::feedback;
    CATENAE_CONSTINIT catenae::memory_of<example::feedback_t> s_memory{};
    // ANCHOR_END: memory

    // ANCHOR: callback
    /// A callback of a hop, 64 frames: the microphone in, the loudspeaker's feed out.
    void callback(const std::array<float, k_hop>& microphone, std::array<float, k_hop>& feed) noexcept {
        s_feedback.process(s_memory, microphone, feed);
    }
    // ANCHOR_END: callback

    // ANCHOR: events
    /// The loop's canceller and its part of the state, where its guard's events are sent.
    example::feedback_canceller& canceller() noexcept {
        return s_feedback.stage<example::loop_t>().canceller();
    }

    catenae::state_of<example::feedback_canceller>& canceller_state() noexcept {
        return example::loop_t::canceller_state(s_feedback.stage_state<example::loop_t>(s_memory.state));
    }

    /// The system's gain, between calls: the forward path's weight of the residual.
    void set_gain(float gain) noexcept {
        s_feedback.stage<example::loop_t>().forward().set_design(example::forward_at(gain).design());
    }
    // ANCHOR_END: events

    /// A portable draw, uniform over [-1, 1): a linear congruential generator's top 24 bits.
    struct draw {
        std::uint32_t seed;

        float operator()() noexcept {
            seed = seed * 1664525u + 1013904223u;
            return static_cast<float>(seed >> 8) / 8388608.0f - 1.0f;
        }
    };

    constexpr double k_pi = 3.14159265358979323846;

    /// The room from the loudspeaker to the microphone: 1100 frames, a direct path 192 frames late,
    /// then a tail falling 60 dB by its end, of unit energy, heard through the loudspeaker's band, an
    /// 80 Hz high-pass of order 2 and a 16 kHz low-pass of order 4 (Butterworth's, by the bilinear
    /// transform): a loudspeaker does not drive the loop below its band, where a raw room can.
    constexpr std::size_t k_room = 1100;

    std::array<float, k_room> make_room() noexcept {
        std::array<double, k_room> h{};
        draw                       d{5u};
        double                     energy = 0.0;
        for (std::size_t n = 192; n < k_room; ++n) {
            const double decay = std::exp(-6.9 * static_cast<double>(n - 192) / static_cast<double>(k_room - 192));
            h[n]               = static_cast<double>(static_cast<float>(decay * static_cast<double>(d())));
            energy += h[n] * h[n];
        }
        for (double& v : h) {
            v /= std::sqrt(energy);
        }
        // The band's three sections, each b0, b1, b2, a1, a2, run over the room in direct form II
        // transposed: the order-2 high-pass, then the order-4 low-pass's two sections.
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
            for (double& v : h) {
                const double in  = v;
                const double out = c[0] * in + z1;
                z1               = c[1] * in - c[3] * out + z2;
                z2               = c[2] * in - c[4] * out;
                v                = out;
            }
        }
        std::array<float, k_room> room{};
        for (std::size_t n = 0; n < k_room; ++n) {
            room[n] = static_cast<float>(h[n]);
        }
        return room;
    }

    /// The room's largest gain over 8192 frequencies to Nyquist, in dB: the loop around it alone
    /// rings past the gain that undoes it.
    double room_peak_db(const std::array<float, k_room>& h) noexcept {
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

    /// A talker: noise through a one-pole low-pass whose corner is near 1.7 kHz, in syllables of
    /// 250 ms with gaps of 150 ms, at -26 dBFS RMS while it talks.
    struct talker {
        draw   noise;
        double y = 0.0;
        double t = 0.0;

        float operator()() noexcept {
            constexpr double a = 0.2;
            y += a * (static_cast<double>(noise()) - y);
            const double phase = std::fmod(t, 0.4);
            t += 1.0 / static_cast<double>(k_rate);
            // The low-pass keeps a / (2 - a) of the draw's power, which is 1/3.
            const double scale = 0.05 / std::sqrt(a / (2.0 - a) / 3.0);
            return phase < 0.25 ? static_cast<float>(scale * y) : 0.0f;
        }
    };

    double db(double power) {
        return 10.0 * std::log10(power);
    }

    /// The loop's surroundings: the room, the talker, the microphone's own noise and the feeds' last
    /// frames, frame n at n % k_room.
    struct scene {
        std::array<float, k_room> room;
        talker                    voice{draw{2u}};
        draw                      hiss{13u};
        std::array<float, k_room> fed{};

        /// The microphone over call `call`'s hop: the talker into `source`, and with it its own noise
        /// at -70 dBFS RMS and the room's copy of the feeds already played into `microphone`; the
        /// room is 192 frames late, past the hop.
        void hear(std::size_t call, std::array<float, k_hop>& source, std::array<float, k_hop>& microphone) noexcept {
            for (std::size_t f = 0; f < k_hop; ++f) {
                const std::size_t n = call * k_hop + f;
                source[f]           = voice();
                float echo          = 0.0f;
                for (std::size_t k = 192; k < k_room; ++k) {
                    echo += room[k] * fed[(n + k_room - k) % k_room];
                }
                microphone[f] = source[f] + echo + 0.000548f * hiss(); // 0.000548 / sqrt(3): -70 dBFS
            }
        }
    };

    /// The end of the soundcheck, its thresholds written back into the guard's design; false where
    /// it sampled nothing or a threshold is not finite.
    bool end_soundcheck() noexcept {
        // ANCHOR: thresholds
        canceller().end_soundcheck(canceller_state());
        const auto check = example::feedback_canceller::reading(canceller_state()).microphones[0].guard.soundcheck;
        if (check.hops > 0) {
            const auto guard = canceller().design().guard().with_thresholds(0, check.d_db, check.a_db);
            canceller().set_design(canceller().design().with_guard(guard));
        }
        // ANCHOR_END: thresholds
        std::printf("the soundcheck sampled %u hops: D at %.1f dB and A' at %.1f dB, written back\n",
                    static_cast<unsigned>(check.hops), static_cast<double>(check.d_db),
                    static_cast<double>(check.a_db));
        return check.hops > 0 && std::isfinite(check.d_db) && std::isfinite(check.a_db);
    }

} // namespace


int main() {
    bool ok = true;
    s_feedback.reset(s_memory.state);
    scene        around{make_room()};
    const double peak_db = room_peak_db(around.room);
    std::printf("the room's largest gain is %+.1f dB: alone, the loop rings past %+.1f dB\n", peak_db, -peak_db);

    // Thirteen seconds of the talker into a microphone whose own noise is at -70 dBFS RMS: seven at
    // 6 dB below the room's limit, a soundcheck sampling 1 to 4 s of them, its thresholds written
    // back; then six at 6 dB past the limit, the last three measured.
    const float below = static_cast<float>(std::pow(10.0, (-peak_db - 6.0) / 20.0));
    const float above = static_cast<float>(std::pow(10.0, (-peak_db + 6.0) / 20.0));
    set_gain(below);
    std::array<float, k_hop> microphone{};
    std::array<float, k_hop> feed{};
    std::array<float, k_hop> source{};
    double                   feed_power   = 0.0;
    double                   source_power = 0.0;
    bool                     finite       = true;
    constexpr std::size_t    calls        = 13 * k_rate / k_hop;
    for (std::size_t call = 0; call < calls; ++call) {
        const double t = static_cast<double>(call * k_hop) / static_cast<double>(k_rate);
        if (call == k_rate / k_hop) {
            // ANCHOR: soundcheck
            canceller().begin_soundcheck(canceller_state());
            // ANCHOR_END: soundcheck
        }
        if (call == 4 * k_rate / k_hop) {
            const bool sampled = end_soundcheck();
            ok                 = ok && sampled;
        }
        if (call == 7 * k_rate / k_hop) {
            set_gain(above);
        }
        around.hear(call, source, microphone);
        callback(microphone, feed);
        for (std::size_t f = 0; f < k_hop; ++f) {
            around.fed[(call * k_hop + f) % k_room] = feed[f];
            finite                                  = finite && std::isfinite(feed[f]);
            if (t >= 10.0) {
                // The last three seconds: the feed against the talker at the system's gain.
                feed_power += static_cast<double>(feed[f]) * static_cast<double>(feed[f]);
                source_power += static_cast<double>(above * source[f]) * static_cast<double>(above * source[f]);
            }
        }
    }
    const double held  = db(feed_power / source_power);
    const auto   guard = example::feedback_canceller::reading(canceller_state()).microphones[0].guard;
    std::printf("6 dB past the room's limit: the feed %+.1f dB against the talker at that gain, "
                "the guard open at %+.1f dB, %u trips\n",
                held, static_cast<double>(guard.gain_db), static_cast<unsigned>(guard.trips));
    ok = ok && finite && std::fabs(held) < 3.0 && guard.mode == catenae::howl_guard_mode::open && guard.trips == 0;

    // ANCHOR: clear
    canceller().clear(canceller_state());
    // ANCHOR_END: clear
    const auto cleared = example::feedback_canceller::reading(canceller_state()).microphones[0].guard;
    std::printf("cleared: %u strikes, a level of %+.1f dB\n", static_cast<unsigned>(cleared.strikes),
                static_cast<double>(cleared.level_db));
    ok = ok && cleared.strikes == 0 && std::fpclassify(cleared.level_db) == FP_ZERO;

    std::printf("CATENAE_EXAMPLE_DONE ok=%d\n", ok ? 1 : 0);
    return ok ? 0 : 1;
}
