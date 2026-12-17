// A talker who pauses, in a closed loop: the feedback presets of both cores, as MuTap's
// pem_afc_preset sets them, and each with its protection against a jump in the near end on (the
// Kalman core's transient floor at 4, the NLMS core's IPC step scaling and transient gate at 4,
// the gate MuTap's burst claim measures). Throwaway evidence for the design's 12.9.
//
// The loop is the feedback example's: one microphone at 48 kHz in hops of 64 frames, a room of
// 1100 frames whose direct path is 192 frames late, through the loudspeaker's band of the battery's
// loops (an 80 Hz high-pass of order 2 and a 16 kHz low-pass of order 4), feedback_loop's delay of
// 95 frames past a hop, and the residual times the system's gain as the forward path. A talker is
// white at -26 dBFS RMS, in syllables of 250 ms and gaps of 150 ms or without gaps, and the
// microphone has a floor of white noise at -70 dBFS RMS or none. A run is at 20 dB under the room's
// limit from reset for 8 s, or 6 dB under it for 7 s and then 6 dB over it for 6 s; a line prints
// the feed's power over its last 3 s against the talker's times the gain, which a loop holding
// its gain keeps near 0 dB.
//
// Copyright 2026 Timothy Place

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>

#include "catenae/canceller.h"
#include "catenae/chain.h"
#include "catenae/feedback_loop.h"
#include "catenae/mix.h"

namespace {

    constexpr std::size_t k_hop  = 64;
    constexpr std::size_t k_rate = 48000;
    constexpr std::size_t k_room = 1100;
    constexpr double      k_pi   = 3.14159265358979323846;

    using speech = catenae::speech_prewhitening<float, 16, 400, 1024>;
    using fwd    = catenae::mix<float, 3, 1>;

    struct draw {
        std::uint32_t seed;

        float operator()() {
            seed = seed * 1664525u + 1013904223u;
            return static_cast<float>(seed >> 8) / 8388608.0f - 1.0f;
        }
    };

    std::array<float, k_room> make_room(unsigned seed) {
        std::array<double, k_room> x{};
        draw                       d{seed};
        double                     energy = 0.0;
        for (std::size_t n = 192; n < k_room; ++n) {
            x[n] = std::exp(-6.9 * static_cast<double>(n - 192) / static_cast<double>(k_room - 192)) *
                   static_cast<double>(d());
            energy += x[n] * x[n];
        }
        for (double& v : x) {
            v /= std::sqrt(energy);
        }
        const auto section = [](double fc, double q, bool hp) {
            const double k = std::tan(k_pi * fc / 48000.0), k2 = k * k, norm = 1.0 / (1.0 + k / q + k2);
            const double b0 = hp ? norm : k2 * norm;
            return std::array<double, 5>{b0, hp ? -2.0 * b0 : 2.0 * b0, b0, 2.0 * (k2 - 1.0) * norm,
                                         (1.0 - k / q + k2) * norm};
        };
        const std::array<std::array<double, 5>, 3> band{section(80.0, 1.0 / std::sqrt(2.0), true),
                                                        section(16000.0, 1.0 / (2.0 * std::cos(k_pi / 8.0)), false),
                                                        section(16000.0, 1.0 / (2.0 * std::cos(3.0 * k_pi / 8.0)), false)};
        for (const auto& c : band) {
            double z1 = 0.0, z2 = 0.0;
            for (double& v : x) {
                const double in = v, out = c[0] * in + z1;
                z1 = c[1] * in - c[3] * out + z2;
                z2 = c[2] * in - c[4] * out;
                v  = out;
            }
        }
        std::array<float, k_room> h{};
        for (std::size_t n = 0; n < k_room; ++n) {
            h[n] = static_cast<float>(x[n]);
        }
        return h;
    }

    double peak_db(const std::array<float, k_room>& h) {
        double peak = 0.0;
        for (std::size_t i = 0; i < 8192; ++i) {
            const double w  = k_pi * (static_cast<double>(i) + 0.5) / 8192.0;
            double       re = 0.0, im = 0.0;
            for (std::size_t n = 0; n < k_room; ++n) {
                re += static_cast<double>(h[n]) * std::cos(w * static_cast<double>(n));
                im -= static_cast<double>(h[n]) * std::sin(w * static_cast<double>(n));
            }
            peak = std::fmax(peak, re * re + im * im);
        }
        return 10.0 * std::log10(peak);
    }

    struct scene {
        bool   gaps;
        bool   floor;
        double start_db; ///< the gain from reset, against the room's limit
        double end_db;   ///< from 7 s, where the run is 13 s long; equal to start_db, 8 s
    };

    template <typename C>
    double run(const C& canceller, const scene& s, unsigned room_seed) {
        using loop_t = catenae::feedback_loop<C, fwd, 512>;
        typename loop_t::design_type d{};
        d.delay  = 95;
        d.closed = true;
        auto chain = catenae::chain(loop_t{d, canceller, fwd{catenae::mix_design<float, 3, 1>{{0.0f, 1.0f, 0.0f}, 0u}}});
        auto mem   = std::make_unique<catenae::memory_of<decltype(chain)>>();
        chain.reset(mem->state);
        const auto   room  = make_room(room_seed);
        const double peak  = peak_db(room);
        const bool   steps = s.end_db > s.start_db || s.end_db < s.start_db;
        const double total = steps ? 13.0 : 8.0;
        const auto   gain  = [&](double db) { return static_cast<float>(std::pow(10.0, (db - peak) / 20.0)); };
        const auto   set   = [&](double db) {
            chain.template stage<loop_t>().forward().set_design(catenae::mix_design<float, 3, 1>{{0.0f, gain(db), 0.0f}, 0u});
        };
        set(s.start_db);
        draw                      voice{2u}, hiss{13u};
        std::array<float, k_room> fed{};
        std::array<float, k_hop>  in{}, feed{}, src{};
        double                    fp = 0.0, sp = 0.0;
        const float               g  = gain(s.end_db);
        const std::size_t         calls = static_cast<std::size_t>(total * k_rate / k_hop);
        for (std::size_t call = 0; call < calls; ++call) {
            const double t = static_cast<double>(call * k_hop) / k_rate;
            if (steps && call == 7 * k_rate / k_hop) {
                set(s.end_db);
            }
            for (std::size_t f = 0; f < k_hop; ++f) {
                const std::size_t n  = call * k_hop + f;
                const double      tn = static_cast<double>(n) / k_rate;
                const bool        on = !s.gaps || std::fmod(tn, 0.4) < 0.25;
                src[f]               = on ? 0.05f * 1.732f * voice() : 0.0f;
                float echo           = 0.0f;
                for (std::size_t k = 192; k < k_room; ++k) {
                    echo += room[k] * fed[(n + k_room - k) % k_room];
                }
                in[f] = src[f] + echo + (s.floor ? 0.000548f * hiss() : 0.0f);
            }
            const auto& cin = in;
            chain.process(*mem, cin, feed);
            for (std::size_t f = 0; f < k_hop; ++f) {
                fed[(call * k_hop + f) % k_room] = feed[f];
                if (t >= total - 3.0) {
                    fp += static_cast<double>(feed[f]) * static_cast<double>(feed[f]);
                    sp += static_cast<double>(g * src[f]) * static_cast<double>(g * src[f]);
                }
            }
        }
        return 10.0 * std::log10(fp / sp);
    }

    template <typename C>
    C kalman_canceller(float transient_floor) {
        auto spec            = C::spec_type::feedback(48000.0f, 64);
        spec.transient_floor = transient_floor;
        return *C::from_spec(spec);
    }

    template <typename C>
    C nlms_canceller(bool gated) {
        auto spec = C::spec_type::feedback(48000.0f, 64);
        if (gated) {
            spec.ipc_step_scaling       = true;
            spec.transient_freeze_ratio = 4.0f;
        }
        return *C::from_spec(spec);
    }

} // namespace

int main() {
    using kalman_c = catenae::canceller<float, 1, 1, 64, 16, catenae::kalman, speech>;
    using nlms_c   = catenae::canceller<float, 1, 1, 64, 16, catenae::nlms, speech>;
    const scene scenes[] = {{true, true, -20.0, -20.0}, {true, false, -20.0, -20.0}, {false, true, -20.0, -20.0},
                            {true, true, -6.0, 6.0},    {true, false, -6.0, 6.0},    {false, true, -6.0, 6.0}};
    std::printf("%-22s %-5s %-6s %-12s %6s %6s %6s\n", "canceller", "gaps", "floor", "gain", "room 5", "room 7", "room 11");
    for (int which = 0; which < 4; ++which) {
        const char* names[] = {"kalman preset", "kalman floor 4", "nlms preset", "nlms gated 4"};
        for (const scene& s : scenes) {
            char gain[32];
            std::snprintf(gain, sizeof gain, s.end_db > s.start_db ? "%+.0f then %+.0f" : "%+.0f", s.start_db, s.end_db);
            std::printf("%-22s %-5s %-6s %-12s", names[which], s.gaps ? "yes" : "no", s.floor ? "-70" : "none", gain);
            for (unsigned room : {5u, 7u, 11u}) {
                double held = 0.0;
                switch (which) {
                case 0: held = run(kalman_canceller<kalman_c>(0.0f), s, room); break;
                case 1: held = run(kalman_canceller<kalman_c>(4.0f), s, room); break;
                case 2: held = run(nlms_canceller<nlms_c>(false), s, room); break;
                default: held = run(nlms_canceller<nlms_c>(true), s, room); break;
                }
                std::printf(" %+6.1f", held);
            }
            std::printf("\n");
        }
    }
    return 0;
}
