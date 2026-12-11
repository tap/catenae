/// @file control_main.cpp
/// @brief A chain with a control in the ratchet: its call against the same stage's run called
/// bare, and the call split at each of several frames, as a host that takes an event there does.
//
// Copyright 2026 Timothy Place
//
// One scenario per binary, chosen at compile time (bare-metal targets have no argv):
//
//   catenae_icount_control_bare_f32       CATENAE_CONTROL_KIND=0: the stage's run called bare,
//                                         with its state and workspace, on spans
//   catenae_icount_control_chain_f32      1: the same stage as a chain of one, its process
//                                         given the control by its stage and unit
//   catenae_icount_control_split_<k>_f32  2: the chain's call split at frame k of each buffer,
//                                         CATENAE_CONTROL_SPLIT=k, at 1, 16 and 48
//
// The stage is a level set by a control, stereo in float: each frame's factor is its control
// clamped to [0, 4], once for both channels, which is what a stage that takes a control does
// with it. Each scenario runs 1000 buffers of 64 stereo frames in place, the audio and the control
// from linear congruential sequences, and folds the first and last value written each buffer
// into a checksum, which is the same in all five.

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <type_traits>

#include "call_marker.h"
#include "catenae/catenae.h"
#include "catenae/compiler.h"

#ifndef CATENAE_CONTROL_KIND
#define CATENAE_CONTROL_KIND 0
#endif

extern "C" std::uint64_t catenae_host_counted() noexcept;


namespace bench_control {

    /// A level set by a control: each frame's factor is the control clamped to [0, 4], 0 for a
    /// value that is not a number, and 1 held.
    class controlled_level : public catenae::one_to_one_immediate {
      public:
        using input_port                  = catenae::port<float, 2>;
        using output_port                 = catenae::port<float, 2>;
        using controls                    = catenae::control_list<catenae::control_port<float, catenae::unit::level>>;
        static constexpr bool is_in_place = true;

        struct state {
            float g; // the last frame's factor
        };

        using workspace = catenae::no_workspace;

        void reset(state& st) const noexcept {
            st.g = 1.0f;
        }

        std::size_t run(state& st, workspace&, catenae::span<const float> in, catenae::span<float> out,
                        catenae::span<const float> level) const noexcept {
            const std::size_t frames = in.size() / 2;
            for (std::size_t frame = 0; frame < frames; ++frame) {
                const float c      = level[frame];
                st.g               = c >= 0.0f ? (c <= 4.0f ? c : 4.0f) : 0.0f;
                out[2 * frame]     = st.g * in[2 * frame];
                out[2 * frame + 1] = st.g * in[2 * frame + 1];
            }
            return frames;
        }

        std::size_t run_held(state& st, workspace&, catenae::span<const float> in,
                             catenae::span<float> out) const noexcept {
            for (std::size_t i = 0; i < in.size(); ++i) {
                out[i] = st.g * in[i];
            }
            return in.size() / 2;
        }
    };

} // namespace bench_control


namespace catenae {

    template <>
    struct is_stage<bench_control::controlled_level> : std::true_type {};

} // namespace catenae


namespace {

    using bench_control::controlled_level;

    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;
    constexpr int           k_blocks    = 1000;
    constexpr std::size_t   k_frames    = 64;


    /// `hash` with `value`'s bytes folded in, FNV-1a-64.
    std::uint64_t fold(std::uint64_t hash, float value) noexcept {
        std::array<unsigned char, sizeof(float)> bytes{};
        std::memcpy(bytes.data(), &value, sizeof(float));
        for (const unsigned char b : bytes) {
            hash ^= b;
            hash *= k_fnv_prime;
        }
        return hash;
    }


    /// The next value of a linear congruential sequence, on [-1, 1) times `scale` plus `offset`.
    float next(std::uint32_t& seed, float scale, float offset) noexcept {
        seed = seed * 1664525u + 1013904223u;
        return offset + scale * (static_cast<float>(seed >> 8) / 8388608.0f - 1.0f);
    }


#if CATENAE_CONTROL_KIND == 0
    constexpr controlled_level k_stage{};
    CATENAE_CONSTINIT controlled_level::state s_state{};
#elif CATENAE_CONTROL_KIND == 1 || CATENAE_CONTROL_KIND == 2
#if CATENAE_CONTROL_KIND == 2 && !defined(CATENAE_CONTROL_SPLIT)
#error "CATENAE_CONTROL_SPLIT: the frame of each buffer at which the call is split"
#endif
    constexpr auto k_path = catenae::chain(controlled_level{});
    using path_t          = decltype(k_path);
    CATENAE_CONSTINIT catenae::memory_of<path_t> s_memory{};
#else
#error "CATENAE_CONTROL_KIND: 0 the stage bare, 1 the chain or 2 the chain's call split"
#endif

} // namespace


// The counted region: callgrind's --toggle-collect names it on the host.
extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    std::uint64_t                   hash = k_fnv_basis;
    std::array<float, k_frames * 2> block{};
    std::array<float, k_frames>     level{};
    std::uint32_t                   seed = 1;
#if CATENAE_CONTROL_KIND == 0
    catenae::no_workspace workspace{};
    k_stage.reset(s_state);
#else
    k_path.reset(s_memory.state);
#endif
    for (int b = 0; b < k_blocks; ++b) {
        for (float& v : block) {
            v = next(seed, 0.5f, 0.0f);
        }
        for (float& v : level) {
            v = next(seed, 1.0f, 1.0f);
        }
        const catenae::span<float>       audio(block);
        const catenae::span<const float> control(level);
#if CATENAE_CONTROL_KIND == 0
        static_cast<void>(k_stage.run(s_state, workspace, audio, audio, control));
#elif CATENAE_CONTROL_KIND == 1
        static_cast<void>(
            k_path.process(s_memory, audio, audio, catenae::control<controlled_level, catenae::unit::level>(control)));
#else
        constexpr std::size_t k_split = CATENAE_CONTROL_SPLIT;
        static_cast<void>(
            k_path.process(s_memory, audio.first(k_split * 2), audio.first(k_split * 2),
                           catenae::control<controlled_level, catenae::unit::level>(control.first(k_split))));
        static_cast<void>(
            k_path.process(s_memory, audio.subspan(k_split * 2), audio.subspan(k_split * 2),
                           catenae::control<controlled_level, catenae::unit::level>(control.subspan(k_split))));
#endif
        hash = fold(fold(hash, block[0]), block[block.size() - 1]);
    }
    return hash;
}


int main() {
    const std::uint64_t hash = catenae_host_counted();
    const auto          high = static_cast<std::uint32_t>(hash / 4294967296ull);
    const auto          low  = static_cast<std::uint32_t>(hash % 4294967296ull);
    std::printf("CATENAE_ICOUNT_DONE ok=1 checksum=%08" PRIx32 "%08" PRIx32 "\n", high, low);
    return 0;
}
