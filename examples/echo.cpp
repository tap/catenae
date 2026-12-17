/// @file echo.cpp
/// @brief The echo path of echo.h in a callback of a hop: a call at 16 kHz over a room, its far end
/// alone, then both ends talking, then the near end alone; how far below the echo the send falls,
/// how much of the near end it keeps, and what the canceller reports (guide: Echo).
//
// Copyright 2026 Timothy Place

#include "echo.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>

#include "catenae/compiler.h"

namespace {

    // ANCHOR: memory
    /// The memory of each chain, static: the path's state is some 100 kB at 16 kHz on a 64-bit host,
    /// 36 kB of it the canceller's filter's spectra, its uncertainty and its rings, and the rest the
    /// suppressor's (notebooks/echo.ipynb reads each layout).
    CATENAE_CONSTINIT catenae::memory_of<example::echo_path_t> s_path{};
    CATENAE_CONSTINIT catenae::memory_of<example::echo_canceller_t> s_canceller{};
    // ANCHOR_END: memory

    constexpr std::size_t k_hop  = example::echo_hop;
    constexpr std::size_t k_rate = 16000;

    // ANCHOR: callback
    /// A callback of a hop, 256 frames: the far end and the microphone in, interleaved, the send out.
    /// Both stages work a hop at a time, so a call of a whole hop writes a whole hop.
    std::size_t callback(const std::array<float, k_hop * 2>& in, std::array<float, k_hop>& send) noexcept {
        return example::echo_path.process(s_path, in, send);
    }
    // ANCHOR_END: callback

    /// The canceller alone over the same hop: the far end, the residual and the estimate out.
    std::size_t canceller_alone(const std::array<float, k_hop * 2>& in, std::array<float, k_hop * 3>& out) noexcept {
        return example::echo_canceller.process(s_canceller, in, out);
    }

    /// A portable draw, uniform over [-1, 1): a linear congruential generator's top 24 bits.
    struct draw {
        std::uint32_t seed;

        float operator()() noexcept {
            seed = seed * 1664525u + 1013904223u;
            return static_cast<float>(seed >> 8) / 8388608.0f - 1.0f;
        }
    };

    /// The room: 800 frames, 50 ms, a direct path 24 frames late, then a tail falling 60 dB by its
    /// end, scaled so that its energy is 0.1: the echo returns 10 dB below the far end.
    constexpr std::size_t k_room = 800;

    std::array<float, k_room> make_room() noexcept {
        std::array<float, k_room> h{};
        draw                      d{7u};
        double                    energy = 0.0;
        for (std::size_t n = 24; n < k_room; ++n) {
            const double decay = std::exp(-6.9 * static_cast<double>(n - 24) / static_cast<double>(k_room - 24));
            h[n]               = static_cast<float>(decay * static_cast<double>(d()));
            energy += static_cast<double>(h[n]) * static_cast<double>(h[n]);
        }
        h[24] = 0.5f;
        energy += 0.25;
        const double scale = std::sqrt(0.1 / energy);
        for (float& v : h) {
            v = static_cast<float>(static_cast<double>(v) * scale);
        }
        return h;
    }

    /// A talker: noise through a one-pole low-pass, in syllables of 250 ms with gaps of 150 ms,
    /// at `rms` while it talks.
    struct talker {
        draw   noise;
        float  rms;
        float  low = 0.0f;
        double t   = 0.0;

        float operator()() noexcept {
            low += 0.2f * (noise() - low);
            const double phase = std::fmod(t, 0.4);
            t += 1.0 / static_cast<double>(k_rate);
            const float gate = phase < 0.25 ? 1.0f : 0.0f;
            return gate * rms * 4.5f * low; // 4.5: the low-passed noise's RMS is about 0.22
        }
    };

    double db(double power) {
        return 10.0 * std::log10(power);
    }

    /// Eight seconds of the call: the far end alone for four, both ends for two, the near end alone
    /// for two.
    constexpr std::size_t k_frames = 8 * k_rate;

    /// Every frame of the call kept, for the powers after: the echo at the microphone, the near end,
    /// the room's noise, the send and the residual.
    struct recording {
        std::array<float, k_frames> echo_at;
        std::array<float, k_frames> near_at;
        std::array<float, k_frames> noise_at;
        std::array<float, k_frames> send_at;
        std::array<float, k_frames> residual_at;
    };

    recording s_kept{};

    /// The call's two ends over the room: the far end at -20 dBFS, its echo at -30, the near end at
    /// -26, the room's noise at -70, and the far end's last frames, newest first at `at`.
    struct call_scene {
        std::array<float, k_room> room = make_room();
        talker                    far_end{draw{1u}, 0.1f};
        talker                    near_end{draw{2u}, 0.05f};
        draw                      floor{3u};
        std::array<float, k_room> played{};
        std::size_t               at = 0;

        /// Frame `n` of the call: the far end and the microphone, interleaved, into `in` at `f`, and
        /// each part kept.
        void frame(std::size_t n, std::size_t f, std::array<float, k_hop * 2>& in) noexcept {
            const double t = static_cast<double>(n) / static_cast<double>(k_rate);
            const float  x = t < 6.0 ? far_end() : 0.0f;
            const float  v = t >= 4.0 ? near_end() : 0.0f;
            at             = (at + k_room - 1) % k_room;
            played[at]     = x;
            float echo     = 0.0f;
            for (std::size_t k = 0; k < k_room; ++k) {
                echo += room[k] * played[(at + k) % k_room];
            }
            s_kept.echo_at[n]  = echo;
            s_kept.near_at[n]  = v;
            in[2 * f]          = x;
            s_kept.noise_at[n] = 0.000316f * floor();
            in[2 * f + 1]      = echo + v + s_kept.noise_at[n];
        }
    };

    /// What the canceller in the path reports after 3.84 s, inside a syllable: how much of the
    /// microphone its estimate explains, whether it has latched, and its rescues.
    bool report_reading() noexcept {
        // ANCHOR: reading
        const auto reading = example::echo_canceller_16k::reading(
            example::echo_path.stage_state<example::echo_canceller_16k>(s_path.state));
        // ANCHOR_END: reading
        const auto& mic = reading.microphones[0];
        std::printf("after 3.84 s: the estimate's power %.3f of the microphone's, %s, rescues %u\n",
                    static_cast<double>(mic.explained), mic.latched ? "latched" : "not latched",
                    static_cast<unsigned>(mic.rescues));
        return mic.latched && !mic.non_finite;
    }

    /// The call, a hop at a time through the path and through the canceller alone, the send and the
    /// residual kept; false where either writes less than a hop, or the reading is not latched.
    bool run_call() noexcept {
        bool                         ok = true;
        call_scene                   scene;
        std::array<float, k_hop * 2> in{};
        std::array<float, k_hop>     send{};
        std::array<float, k_hop * 3> alone{};
        for (std::size_t call = 0; call < k_frames / k_hop; ++call) {
            for (std::size_t f = 0; f < k_hop; ++f) {
                scene.frame(call * k_hop + f, f, in);
            }
            const std::size_t written = callback(in, send);
            ok                        = ok && written == k_hop && canceller_alone(in, alone) == k_hop;
            for (std::size_t f = 0; f < k_hop; ++f) {
                s_kept.send_at[call * k_hop + f]     = send[f];
                s_kept.residual_at[call * k_hop + f] = alone[3 * f + 1];
            }
            if (call + 1 == 240) { // 3.84 s, inside a syllable
                const bool latched = report_reading();
                ok                 = ok && latched;
            }
        }
        return ok;
    }

    /// The far end alone, hop by hop: the first call's estimate overshoots, its residual louder than
    /// its echo; the residual then stays 20 dB below it from some hop on, which is how long the
    /// canceller takes to converge. A hop of the talker's gaps, its echo under -60 dBFS, is skipped.
    bool report_convergence() noexcept {
        double      overshoot = -200.0;
        std::size_t converged = 0;
        for (std::size_t hop = 0; hop < 4 * k_rate / k_hop; ++hop) {
            double e = 0.0;
            double r = 0.0;
            for (std::size_t m = hop * k_hop; m < (hop + 1) * k_hop; ++m) {
                e += static_cast<double>(s_kept.echo_at[m]) * static_cast<double>(s_kept.echo_at[m]);
                r += static_cast<double>(s_kept.residual_at[m]) * static_cast<double>(s_kept.residual_at[m]);
            }
            if (db(e / static_cast<double>(k_hop)) > -60.0) {
                overshoot = std::fmax(overshoot, db(r / e));
                converged = db(e / r) < 20.0 ? hop + 1 : converged;
            }
        }
        std::printf("far end alone: the residual up to %+.1f dB against the echo at first, then 20 dB below it "
                    "from %.2f s\n",
                    overshoot, static_cast<double>(converged * k_hop) / static_cast<double>(k_rate));
        return converged * k_hop < 2 * k_rate;
    }

    /// The call's three windows: the far end alone from 2 s, once the canceller has converged, and
    /// the other two parts from their first half second; -1 outside them.
    int part_of(std::size_t m) noexcept {
        const double t = static_cast<double>(m) / static_cast<double>(k_rate);
        if (t >= 2.0 && t < 4.0) {
            return 0;
        }
        if (t >= 4.5 && t < 6.0) {
            return 1;
        }
        return t >= 6.5 ? 2 : -1;
    }

    /// Each window's powers, its frames' sums.
    struct powers {
        double echo[3]{};
        double near_end[3]{};
        double send[3]{};
        double residual[3]{};
        double noise[3]{};
    };

    /// The windows' powers. The canceller's residual answers the frame it was given; the
    /// suppressor's send is `late` frames later.
    powers measure(std::size_t late) noexcept {
        const auto square = [](float v) { return static_cast<double>(v) * static_cast<double>(v); };
        powers     p;
        for (std::size_t m = 0; m + late < k_frames; ++m) {
            const int part = part_of(m);
            if (part >= 0) {
                p.echo[part] += square(s_kept.echo_at[m]);
                p.near_end[part] += square(s_kept.near_at[m]);
                p.send[part] += square(s_kept.send_at[m + late]);
                p.residual[part] += square(s_kept.residual_at[m]);
                p.noise[part] += square(s_kept.noise_at[m]);
            }
        }
        return p;
    }

    /// The three windows: how far below the echo the residual falls and where the send stands
    /// against the room's noise, which the suppressor's comfort fill keeps it near; then the send
    /// against the near end it carries, with both ends and with the near end alone.
    bool report_parts(const powers& p) noexcept {
        const double cancelled = db(p.echo[0] / p.residual[0]);
        const double floor_db  = db(p.send[0] / p.noise[0]);
        std::printf("far end alone: the residual %.1f dB below the echo, the send %+.1f dB against the room's noise\n",
                    cancelled, floor_db);
        const double kept_both = db(p.send[1] / p.near_end[1]);
        std::printf("both ends: the send %+.1f dB against the near end\n", kept_both);
        const double kept_near = db(p.send[2] / p.near_end[2]);
        std::printf("near end alone: the send %+.2f dB against the near end\n", kept_near);
        return cancelled > 30.0 && std::fabs(floor_db) < 6.0 && std::fabs(kept_both) < 6.0
               && std::fabs(kept_near) < 1.0;
    }

} // namespace


int main() {
    example::echo_path.reset(s_path.state);
    example::echo_canceller.reset(s_canceller.state);
    bool       ok        = run_call();
    const bool converged = report_convergence();
    ok                   = ok && converged;

    const std::size_t late = static_cast<std::size_t>(example::echo_path.latency().nominal + 0.5f);
    std::printf("the send is %lu frames late, %.1f ms\n", static_cast<unsigned long>(late),
                1000.0 * static_cast<double>(late) / static_cast<double>(k_rate));
    const bool parts = report_parts(measure(late));
    ok               = ok && parts;

    std::printf("CATENAE_EXAMPLE_DONE ok=%d\n", ok ? 1 : 0);
    return ok ? 0 : 1;
}
