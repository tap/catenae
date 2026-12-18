/// @file feedback_delay_main.cpp
/// @brief The feedback delay in the ratchet: each read at rest, a glide, a ramp, the time a
/// control, `svf`'s low-pass in the loop at a chunk of 8, and the worst single call of its designer.
//
// Copyright 2026 Timothy Place
//
// One scenario per binary, chosen at compile time (bare-metal targets have no argv). Each but the
// last runs 1000 buffers of 64 frames of stereo float noise through a feedback_delay<float, 2, ...>
// as a chain of one, its line a backing of 9600 frames and its read's span, a time of 4800 frames
// and 0.37 (0 for a truncated read), a glide of 4800 frames, a feedback of 0.5 and a mix of 0.5,
// its loop the DC blocker and its chunk 32, and folds the first and last value written each buffer
// into a checksum. Its designs are made at run time, in the counted run, by the compiled designer:
//
//   catenae_icount_feedback_delay_truncated_f32    CATENAE_FEEDBACK_DELAY_KIND=0: at rest
//   catenae_icount_feedback_delay_linear_f32       1: at rest
//   catenae_icount_feedback_delay_hermite_f32      2: at rest
//   catenae_icount_feedback_delay_glide_f32        3: a glide from 9000 frames to 1000 over 48000,
//                                                  set before the first buffer, still running at
//                                                  the last
//   catenae_icount_feedback_delay_ramp_f32         4: the feedback to 0.8 and the mix to 0.9 over
//                                                  100,000 frames, still running at the last
//   catenae_icount_feedback_delay_control_f32      5: the time a control, a triangle from 4700 to
//                                                  4900 frames, its period 4000 frames
//   catenae_icount_feedback_delay_svf_f32          6: 2 with svf<float, 2, 1>, a low-pass at 0.1
//                                                  cycles a sample, in the loop, its chunk 8
//   catenae_icount_callmax_design_feedback_delay   7: feedback_delay_design<float, hermite, 32>::
//                                                  from_spec() at glides of 0, 1, 480, 4800 and
//                                                  2^24 frames, each bracketed by
//                                                  tools/probe/call_marker.h's markers: the worst
//                                                  single call (QEMU keys only)
//
// The noise and the control are made from integers alone, so no image links the maths library
// for its driver.

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "call_marker.h"
#include "catenae/catenae.h"
#include "catenae/compiler.h"

#ifndef CATENAE_FEEDBACK_DELAY_KIND
#define CATENAE_FEEDBACK_DELAY_KIND 0
#endif

extern "C" std::uint64_t catenae_host_counted() noexcept;


namespace {

    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;


    /// `hash` with `value`'s bytes folded in, FNV-1a-64.
    template <typename T>
    std::uint64_t fold(std::uint64_t hash, T value) noexcept {
        std::array<unsigned char, sizeof(T)> bytes{};
        std::memcpy(bytes.data(), &value, sizeof(T));
        for (const unsigned char b : bytes) {
            hash ^= b;
            hash *= k_fnv_prime;
        }
        return hash;
    }


#if CATENAE_FEEDBACK_DELAY_KIND <= 6
    constexpr int         k_mode   = CATENAE_FEEDBACK_DELAY_KIND;
    constexpr int         k_blocks = 1000;
    constexpr std::size_t k_frames = 64;

#if CATENAE_FEEDBACK_DELAY_KIND == 0
    constexpr catenae::delay_read k_read     = catenae::delay_read::truncated;
    constexpr float               k_fraction = 0.0f;
#elif CATENAE_FEEDBACK_DELAY_KIND == 1
    constexpr catenae::delay_read k_read     = catenae::delay_read::linear;
    constexpr float               k_fraction = 0.37f;
#else
    constexpr catenae::delay_read k_read     = catenae::delay_read::hermite;
    constexpr float               k_fraction = 0.37f;
#endif

#if CATENAE_FEEDBACK_DELAY_KIND == 6
    using loop_type               = catenae::svf<float, 2, 1>;
    constexpr std::size_t k_chunk = 8;
#else
    using loop_type               = catenae::dc_blocker<float, 2>;
    constexpr std::size_t k_chunk = 32;
#endif

    constexpr auto k_control =
        k_mode == 5 ? catenae::feedback_delay_control::frames : catenae::feedback_delay_control::none;

    using echo = catenae::feedback_delay<float, 2, k_read, loop_type, k_chunk, k_control>;

    CATENAE_CONSTINIT catenae::memory_of<catenae::chain<echo>> s_memory{};
    CATENAE_CONSTINIT std::array<float, (9600u + echo::design_type::span) * 2u> s_line{};

    /// A noise value on [-0.25, 0.25).
    constexpr float noise_value(std::uint32_t seed) noexcept {
        return 0.25f * (static_cast<float>(seed >> 8) / 8388608.0f - 1.0f);
    }


    /// The stage of `spec`, over the scenario's loop stage.
    echo stage_of(const catenae::feedback_delay_spec<float>& spec) noexcept {
#if CATENAE_FEEDBACK_DELAY_KIND == 6
        const auto low = catenae::svf_design<float, 1>::from_spec(
            {catenae::svf_response::lowpass, 0.1f, 0.7071f, 0.0f, 0.0f, 0.0f, 0});
        return echo(*echo::design_type::from_spec(spec), loop_type(*low));
#else
        return echo(*echo::design_type::from_spec(spec));
#endif
    }
#endif

} // namespace


// The counted region: callgrind's --toggle-collect names it on the host.
extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    std::uint64_t hash = k_fnv_basis;
#if CATENAE_FEEDBACK_DELAY_KIND <= 6
    const std::uint32_t start = k_mode == 3 ? 9000u : 4800u;
    auto                path  = catenae::chain(stage_of({start, k_fraction, 9600, 4800, 0.5f, 0.5f, 960}));
    path.reset(s_memory, catenae::backing<echo>(s_line));
    if constexpr (k_mode == 3) {
        catenae::apply_design<echo>(path,
                                    *echo::design_type::from_spec({1000, k_fraction, 9600, 48000, 0.5f, 0.5f, 960}));
    }
    else if constexpr (k_mode == 4) {
        catenae::apply_design<echo>(path,
                                    *echo::design_type::from_spec({4800, k_fraction, 9600, 4800, 0.8f, 0.9f, 100000}));
    }
    std::array<float, 2 * k_frames> block{};
    std::array<float, k_frames>     time{};
    std::uint32_t                   seed  = 1;
    std::uint32_t                   frame = 0;
    for (int b = 0; b < k_blocks; ++b) {
        for (float& v : block) {
            seed = seed * 1664525u + 1013904223u;
            v    = noise_value(seed);
        }
        if constexpr (k_mode == 5) {
            // A triangle in integers: 4700 to 4900 frames and back over 4000.
            for (float& t : time) {
                const std::uint32_t phase = frame % 4000u;
                t = 4700.0f + (static_cast<float>(phase < 2000u ? phase : 4000u - phase) * 0.1f);
                ++frame;
            }
            path.process(s_memory, block, block, catenae::control<echo, catenae::unit::frames>(time));
        }
        else {
            path.process(s_memory, block, block);
        }
        hash = fold(fold(hash, block[0]), block[block.size() - 1]);
    }
#else
    using design = catenae::feedback_delay_design<float, catenae::delay_read::hermite, 32>;
    for (const std::uint32_t g : {0u, 1u, 480u, 4800u, 16777216u}) {
        const volatile std::uint32_t glide = g; // read at run time: the designer is not folded away
        catenae_call_begin();
        const auto d = design::from_spec({4800, 0.37f, 9600, glide, 0.5f, 0.5f, 960});
        catenae_call_end();
        hash = d ? fold(fold(hash, d->decay()), d->repeats()) : hash;
    }
#endif
    return hash;
}


int main() {
    const std::uint64_t hash = catenae_host_counted();
    const auto          high = static_cast<std::uint32_t>(hash / 4294967296ull);
    const auto          low  = static_cast<std::uint32_t>(hash % 4294967296ull);
    std::printf("CATENAE_ICOUNT_DONE ok=1 checksum=%08" PRIx32 "%08" PRIx32 "\n", high, low);
    return 0;
}
