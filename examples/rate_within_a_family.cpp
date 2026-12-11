/// @file rate_within_a_family.cpp
/// @brief Rate changes inside one family: a 48 kHz callback into 96 kHz, the 2/3 and by-4
/// conversions counted, and the recursive monitor path's delay against the FIR's (guide:
/// Changing the rate within a family).
//
// Copyright 2026 Timothy Place

#include "rate_within_a_family.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>

#include "catenae/compiler.h"
#include "flush_to_zero.h"

namespace {

    using example::to_96k;
    using example::to_96k_t;

    // ANCHOR: callback
    // A 48 kHz device's callback of 64 stereo frames, written out at 96 kHz: 128 frames, every
    // time, so both buffers are arrays and the compiler checks their sizes.
    CATENAE_CONSTINIT catenae::memory_of<to_96k_t> s_up{};

    void audio_callback(const std::array<float, 64 * 2>& in, std::array<float, 128 * 2>& out) noexcept {
        to_96k.process(s_up, in, out);
    }

    // ANCHOR_END: callback

    /// The frame where channel 0 of `y` is largest.
    template <std::size_t N>
    std::size_t peak_frame(const std::array<float, N>& y) noexcept {
        std::size_t best = 0;
        for (std::size_t f = 0; f < N / 2; ++f) {
            best = std::fabs(y[2 * f]) > std::fabs(y[2 * best]) ? f : best;
        }
        return best;
    }

    /// A click through the callback: the largest output is frame 19, the exact latency.
    bool click_lands_on_the_latency() noexcept {
        to_96k.reset(s_up.state);
        std::array<float, 64 * 2>  in{};
        std::array<float, 128 * 2> out{};
        in[0] = 1.0f;
        in[1] = 1.0f;
        audio_callback(in, out);
        const std::size_t peak = peak_frame(out);
        std::printf("48 -> 96 kHz: a click peaks at output frame %zu; exact latency %u frames\n", peak,
                    static_cast<unsigned>(to_96k_t::exact_latency.up));
        return peak == 19;
    }

    /// From rest, 96 frames at 48 kHz are 64 at 32 kHz and 64 frames are 256 at 192 kHz.
    bool counts_follow_the_ratio() noexcept {
        static catenae::memory_of<example::to_32k_t>  down{};
        static catenae::memory_of<example::to_192k_t> up{};
        example::to_32k.reset(down.state);
        example::to_192k.reset(up.state);
        std::array<float, 96 * 2>  in32{};
        std::array<float, 64 * 2>  out32{};
        std::array<float, 64 * 2>  in192{};
        std::array<float, 256 * 2> out192{};
        const std::size_t          to32 = example::to_32k.process(down, in32, out32);
        // Up by 4 is frame-synchronous: its fixed extent is filled, by its type, and returns nothing.
        example::to_192k.process(up, in192, out192);
        const std::size_t to192 = out192.size() / 2;
        std::printf("48 -> 32 kHz: 96 frames in, %zu out; 48 -> 192 kHz: 64 in, %zu out\n", to32, to192);
        return to32 == 64 && to192 == 256;
    }

    /// The monitor path's nominal delay against the FIR half-band's, in frames at 48 kHz, and its
    /// gain at DC.
    bool monitor_is_quicker() noexcept {
        static catenae::memory_of<example::monitor_t> m{};
        example::monitor.reset(m.state);
        std::array<float, 512 * 2> in{};
        std::array<float, 256 * 2> out{};
        in.fill(0.5f);
        const std::size_t written = example::monitor.process(m, in, out);
        const float       settled = out[2 * (written - 1)];
        const float       iir     = example::monitor.latency().nominal;
        const float       fir     = example::fir_monitor.latency().nominal;
        std::printf("96 -> 48 kHz: the recursive monitor path %.2f frames, the FIR half-band %.2f; DC %.6f\n",
                    static_cast<double>(iir), static_cast<double>(fir), static_cast<double>(settled));
        return written == 256 && iir < 2.0f && std::fabs(fir - 9.5f) < 1e-6f && std::fabs(settled - 0.5f) < 1e-3f;
    }

    /// The codec paths' nominal delays against the FIR down by 3, in frames at 16 kHz and at 8 kHz,
    /// their counts from rest and their gain at DC.
    bool codec_paths_are_quicker() noexcept {
        static catenae::memory_of<example::to_16k_t> wide{};
        static catenae::memory_of<example::to_8k_t>  narrow{};
        example::to_16k.reset(wide.state);
        example::to_8k.reset(narrow.state);
        std::array<float, 768 * 2> in{};
        std::array<float, 256 * 2> out16{};
        std::array<float, 128 * 2> out8{};
        in.fill(0.5f);
        const std::size_t to16  = example::to_16k.process(wide, in, out16);
        const std::size_t to8   = example::to_8k.process(narrow, in, out8);
        const float       dc16  = out16[2 * (to16 - 1)];
        const float       dc8   = out8[2 * (to8 - 1)];
        const float       iir16 = example::to_16k.latency().nominal;
        const float       iir8  = example::to_8k.latency().nominal;
        const float       fir   = example::fir_to_16k.latency().nominal;
        std::printf("48 -> 16 kHz: the recursive path %.2f frames, the FIR down by 3 %.2f; 768 frames in, %zu out; "
                    "DC %.6f\n",
                    static_cast<double>(iir16), static_cast<double>(fir), to16, static_cast<double>(dc16));
        std::printf("48 -> 8 kHz: the recursive cascade by 6 and its filter %.2f frames; 768 frames in, %zu out; DC "
                    "%.6f\n",
                    static_cast<double>(iir8), to8, static_cast<double>(dc8));
        return to16 == 256 && to8 == 128 && iir16 < fir && std::fabs(dc16 - 0.5f) < 1e-3f
               && std::fabs(dc8 - 0.5f) < 1e-3f;
    }

} // namespace


int main() {
#if CATENAE_FLUSH_TO_ZERO
    example::flush_subnormals_on_this_thread(); // once, before the recursive stages run (AOU-008)
#endif
    const bool clicked = click_lands_on_the_latency();
    const bool counted = counts_follow_the_ratio();
    const bool quicker = monitor_is_quicker();
    const bool codec   = codec_paths_are_quicker();
    std::printf("the 48 -> 96 kHz state: %zu bytes; its workspace: %zu bytes\n", sizeof(catenae::state_of<to_96k_t>),
                sizeof(catenae::workspace_of<to_96k_t>));
    const bool ok = clicked && counted && quicker && codec;
    std::printf("CATENAE_EXAMPLE_DONE ok=%d\n", ok ? 1 : 0);
    return ok ? 0 : 1;
}
