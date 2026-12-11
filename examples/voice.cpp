/// @file voice.cpp
/// @brief The oscillators of voice.h run a second each, in callbacks of 64 frames: the carrier
/// under the modulator's frequency, the synced saw under the sync source's phase, and the saw at
/// twice the rate through each decimator (guide: A voice).
//
// Copyright 2026 Timothy Place

#include "voice.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>

#include "catenae/chain.h"
#include "flush_to_zero.h"

namespace {

    using stereo  = std::array<float, 64 * 2>;
    using control = std::array<float, 64>;

    // ANCHOR: memory
    /// The memory of each chain, static.
    CATENAE_CONSTINIT catenae::memory_of<decltype(example::fm_voice)> s_fm_memory{};
    CATENAE_CONSTINIT catenae::memory_of<decltype(example::modulator)> s_modulator_memory{};
    CATENAE_CONSTINIT catenae::memory_of<decltype(example::sync_source)> s_source_memory{};
    CATENAE_CONSTINIT catenae::memory_of<decltype(example::synced_voice)> s_synced_memory{};
    CATENAE_CONSTINIT catenae::memory_of<decltype(example::twice)> s_twice_memory{};
    CATENAE_CONSTINIT catenae::memory_of<decltype(example::twice_iir)> s_twice_iir_memory{};
    // ANCHOR_END: memory

    // ANCHOR: callbacks
    /// The carrier under FM: the modulator's frequencies first, a frame each, then the carrier.
    void fm_callback(stereo& out, control& frequency) noexcept {
        static constexpr control clock{};
        example::modulator.process(s_modulator_memory, clock, frequency);
        example::fm_voice.process(s_fm_memory, out, out,
                                  catenae::control<example::carrier, catenae::unit::frequency>(frequency));
    }

    /// The synced saw: the source's phases first, then the saw restarted where they rise through 0.
    void sync_callback(stereo& out, control& phase) noexcept {
        static constexpr control clock{};
        example::sync_source.process(s_source_memory, clock, phase);
        example::synced_voice.process(s_synced_memory, out, out,
                                      catenae::control<example::synced, catenae::unit::phase>(phase));
    }

    /// The saw at twice the rate: 128 frames of 96 kHz made, 64 of 48 kHz written.
    std::size_t twice_callback(stereo& out) noexcept {
        static constexpr std::array<float, 128 * 2> clock{};
        return example::twice.process(s_twice_memory, clock, out);
    }
    // ANCHOR_END: callbacks

    /// The same through the recursive half-band.
    std::size_t twice_iir_callback(stereo& out) noexcept {
        static constexpr std::array<float, 128 * 2> clock{};
        return example::twice_iir.process(s_twice_iir_memory, clock, out);
    }

    /// The largest magnitude among `values`, and `so_far`.
    template <typename Array>
    double largest(const Array& values, double so_far) noexcept {
        for (const float v : values) {
            so_far = std::fmax(so_far, std::fabs(static_cast<double>(v)));
        }
        return so_far;
    }

    constexpr std::size_t calls = 48000 / 64 * 2; // two seconds, the second measured


    /// The carrier: its frequency 220 Hz to 660 Hz, a sample never past its amplitude.
    bool run_fm() noexcept {
        example::fm_voice.reset(s_fm_memory.state);
        example::modulator.reset(s_modulator_memory.state);
        stereo  out{};
        control frequency{};
        double  lowest  = 1e9;
        double  highest = 0.0;
        double  most    = 0.0;
        for (std::size_t call = 0; call < calls; ++call) {
            fm_callback(out, frequency);
            if (call >= calls / 2) {
                for (const float c : frequency) {
                    lowest  = std::fmin(lowest, static_cast<double>(c) * 24000.0);
                    highest = std::fmax(highest, static_cast<double>(c) * 24000.0);
                }
                most = largest(out, most);
            }
        }
        std::printf("fm: the carrier from %.1f Hz to %.1f Hz, its largest sample %.4f\n", lowest, highest, most);
        return std::fabs(lowest - 220.0) < 0.1 && std::fabs(highest - 660.0) < 0.1 && most <= 0.5;
    }


    /// The synced saw: the source rises through 0 440 times a second, and each restart keeps the
    /// saw within its amplitude.
    bool run_sync() noexcept {
        example::sync_source.reset(s_source_memory.state);
        example::synced_voice.reset(s_synced_memory.state);
        stereo      out{};
        control     phase{};
        float       before   = 0.0f;
        std::size_t restarts = 0;
        double      most     = 0.0;
        for (std::size_t call = 0; call < calls; ++call) {
            sync_callback(out, phase);
            if (call >= calls / 2) {
                for (const float p : phase) {
                    restarts += before < 0.0f && p >= 0.0f ? 1u : 0u;
                    before = p;
                }
                most = largest(out, most);
            }
            else {
                before = phase[63];
            }
        }
        std::printf("sync: %u restarts in a second, the largest sample %.4f\n", static_cast<unsigned>(restarts), most);
        return restarts == 440 && most <= 0.5;
    }


    /// The saw at twice the rate: 64 frames a callback, ringing at its edges past the amplitude by
    /// what each decimator's card states, 1.13 and 1.36 times it for a saw.
    bool run_twice() noexcept {
        example::twice.reset(s_twice_memory.state);
        example::twice_iir.reset(s_twice_iir_memory.state);
        stereo out{};
        bool   ok       = true;
        double most     = 0.0;
        double most_iir = 0.0;
        for (std::size_t call = 0; call < calls; ++call) {
            ok = ok && twice_callback(out) == 64;
            if (call >= calls / 2) {
                most = largest(out, most);
            }
            ok = ok && twice_iir_callback(out) == 64;
            if (call >= calls / 2) {
                most_iir = largest(out, most_iir);
            }
        }
        const catenae::stage_latency fir_latency = example::twice.latency();
        const catenae::stage_latency iir_latency = example::twice_iir.latency();
        std::printf(
            "twice: into down2 the largest sample %.4f, %.1f frames late; into iir_down2 %.4f, %.1f frames late\n",
            most, static_cast<double>(fir_latency.nominal), most_iir, static_cast<double>(iir_latency.nominal));
        return ok && most <= 0.5 * 1.13 && most_iir <= 0.5 * 1.36;
    }

} // namespace


int main() {
#if CATENAE_FLUSH_TO_ZERO
    example::flush_subnormals_on_this_thread(); // the audio thread's, before its first callback (AOU-008)
#endif
    const bool fm    = run_fm();
    const bool sync  = run_sync();
    const bool twice = run_twice();
    const bool ok    = fm && sync && twice;
    std::printf("CATENAE_EXAMPLE_DONE ok=%d\n", ok ? 1 : 0);
    return ok ? 0 : 1;
}
