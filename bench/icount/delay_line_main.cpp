/// @file delay_line_main.cpp
/// @brief The delay line in the ratchet: each read at rest and in a fade, Hermite's in three
/// reads, and the worst single call of its designer.
//
// Copyright 2026 Timothy Place
//
// One scenario per binary, chosen at compile time (bare-metal targets have no argv). Each but the
// last runs 1000 buffers of 64 frames of stereo float noise through a delay_line<float, 2, Read>
// as a chain of one, its line a backing of 9600 frames and its reach, a time of 4800 frames and
// 0.37 (0 for a truncated read), and folds the first and last value written each buffer into a
// checksum:
//
//   catenae_icount_delay_line_truncated_f32        CATENAE_DELAY_LINE_KIND=0: at rest
//   catenae_icount_delay_line_linear_f32           1: at rest
//   catenae_icount_delay_line_hermite_f32          2: at rest
//   catenae_icount_delay_line_truncated_fade_f32   3: two reads, a fade to 4700 frames begun
//                                                  before the first buffer and longer than the run
//   catenae_icount_delay_line_linear_fade_f32      4: the same
//   catenae_icount_delay_line_hermite_fade_f32     5: the same
//   catenae_icount_delay_line_hermite_three_f32    6: three reads, a second fade, to 4600 frames,
//                                                  begun after the first buffer
//   catenae_icount_callmax_design_delay_line       7: delay_line_design<float, hermite>::from_spec()
//                                                  at the fractions 0, 0.1, 0.37, 0.5 and 0.9,
//                                                  each bracketed by tools/probe/call_marker.h's
//                                                  markers: the worst single call (QEMU keys only)

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "call_marker.h"
#include "catenae/catenae.h"
#include "catenae/compiler.h"

#ifndef CATENAE_DELAY_LINE_KIND
#define CATENAE_DELAY_LINE_KIND 0
#endif

extern "C" std::uint64_t catenae_host_counted() noexcept;


namespace {

    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;
#if CATENAE_DELAY_LINE_KIND <= 6
    constexpr int         k_blocks = 1000;
    constexpr std::size_t k_frames = 64;
#endif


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


#if CATENAE_DELAY_LINE_KIND <= 6
#if CATENAE_DELAY_LINE_KIND == 0 || CATENAE_DELAY_LINE_KIND == 3
    constexpr catenae::delay_read k_read     = catenae::delay_read::truncated;
    constexpr float               k_fraction = 0.0f;
#elif CATENAE_DELAY_LINE_KIND == 1 || CATENAE_DELAY_LINE_KIND == 4
    constexpr catenae::delay_read k_read     = catenae::delay_read::linear;
    constexpr float               k_fraction = 0.37f;
#else
    constexpr catenae::delay_read k_read     = catenae::delay_read::hermite;
    constexpr float               k_fraction = 0.37f;
#endif

    using line = catenae::delay_line<float, 2, k_read>;

    constexpr std::uint32_t k_fade  = CATENAE_DELAY_LINE_KIND >= 3 ? 0x7FFFFFFFu : 0u;
    constexpr auto          k_rest  = *line::from_spec({4800, k_fraction, 9600, k_fade});
    constexpr auto          k_first = *line::design_type::from_spec({4700, k_fraction, 9600, k_fade});
    constexpr auto          k_then  = *line::design_type::from_spec({4600, k_fraction, 9600, k_fade});

    CATENAE_CONSTINIT auto s_path = catenae::chain(k_rest);

    CATENAE_CONSTINIT catenae::memory_of<catenae::chain<line>> s_memory{};
    CATENAE_CONSTINIT std::array<float, k_rest.backing_size()> s_line{};
#endif

} // namespace


// The counted region: callgrind's --toggle-collect names it on the host.
extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    std::uint64_t hash = k_fnv_basis;
#if CATENAE_DELAY_LINE_KIND <= 6
    std::array<float, 2 * k_frames> block{};
    std::uint32_t                   seed = 1;
    s_path.reset(s_memory, catenae::backing<line>(s_line));
    if (CATENAE_DELAY_LINE_KIND >= 3) {
        catenae::apply_design<line>(s_path, k_first);
    }
    for (int b = 0; b < k_blocks; ++b) {
        if (CATENAE_DELAY_LINE_KIND == 6 && b == 1) {
            catenae::apply_design<line>(s_path, k_then);
        }
        for (float& v : block) {
            seed = seed * 1664525u + 1013904223u;
            v    = 0.25f * (static_cast<float>(seed >> 8) / 8388608.0f - 1.0f);
        }
        s_path.process(s_memory, block, block);
        hash = fold(fold(hash, block[0]), block[block.size() - 1]);
    }
#else
    for (const float f : {0.0f, 0.1f, 0.37f, 0.5f, 0.9f}) {
        const volatile float fraction = f; // read at run time: the designer is not folded away
        catenae_call_begin();
        const auto d =
            catenae::delay_line_design<float, catenae::delay_read::hermite>::from_spec({4800, fraction, 9600, 256});
        catenae_call_end();
        hash = d ? fold(fold(hash, d->read().weights[1]), d->deviation()) : hash;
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
