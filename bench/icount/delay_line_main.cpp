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
//   catenae_icount_delay_line_hermite_q31          8: 2 in q31, its fraction 0.37 as a Q0.32 word
//   catenae_icount_delay_line_hermite_fade_q31     9: 5 in q31
//   catenae_icount_delay_line_hermite_three_q31    10: 6 in q31
//   catenae_icount_delay_line_hermite_q15          11: 2 in q15
//   catenae_icount_delay_line_hermite_fade_q15     12: 5 in q15
//   catenae_icount_callmax_design_delay_line_q31   13: 7 in q31, in integers
//
// In fixed point the noise is the same values as words of the format.

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>

#include "call_marker.h"
#include "catenae/catenae.h"
#include "catenae/compiler.h"

#ifndef CATENAE_DELAY_LINE_KIND
#define CATENAE_DELAY_LINE_KIND 0
#endif

// The scenario's mode, 0 to 7 as in float, and its format: 0 float, 1 q31, 2 q15.
#if CATENAE_DELAY_LINE_KIND <= 7
#define CATENAE_DELAY_LINE_MODE CATENAE_DELAY_LINE_KIND
#define CATENAE_DELAY_LINE_FORMAT 0
#elif CATENAE_DELAY_LINE_KIND <= 10
#define CATENAE_DELAY_LINE_MODE (CATENAE_DELAY_LINE_KIND == 8 ? 2 : CATENAE_DELAY_LINE_KIND - 4)
#define CATENAE_DELAY_LINE_FORMAT 1
#elif CATENAE_DELAY_LINE_KIND <= 12
#define CATENAE_DELAY_LINE_MODE (CATENAE_DELAY_LINE_KIND == 11 ? 2 : 5)
#define CATENAE_DELAY_LINE_FORMAT 2
#else
#define CATENAE_DELAY_LINE_MODE 7
#define CATENAE_DELAY_LINE_FORMAT 1
#endif

extern "C" std::uint64_t catenae_host_counted() noexcept;


namespace {

    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;
#if CATENAE_DELAY_LINE_MODE <= 6
    constexpr int         k_blocks = 1000;
    constexpr std::size_t k_frames = 64;
#endif
#if CATENAE_DELAY_LINE_FORMAT == 0
    using format = float;
#elif CATENAE_DELAY_LINE_FORMAT == 1
    using format = catenae::q31;
#else
    using format = catenae::q15;
#endif
    using word = catenae::storage_t<format>;

#if CATENAE_DELAY_LINE_MODE <= 6
    constexpr int k_mode = CATENAE_DELAY_LINE_MODE;

    /// A noise value on [-0.25, 0.25) in the format.
#if CATENAE_DELAY_LINE_FORMAT == 0
    constexpr word noise_value(std::uint32_t seed) noexcept {
        return 0.25f * (static_cast<float>(seed >> 8) / 8388608.0f - 1.0f);
    }
#else
    constexpr word noise_value(std::uint32_t seed) noexcept {
        // The top bits as a signed word, a quarter of full scale.
        constexpr int bits = std::numeric_limits<word>::digits + 1;
        const auto    v    = static_cast<std::int64_t>(seed >> (32 - bits)) - (std::int64_t{1} << (bits - 1));
        return static_cast<word>(catenae::shift_right(v, 2));
    }
#endif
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


#if CATENAE_DELAY_LINE_MODE <= 6
#if CATENAE_DELAY_LINE_MODE == 0 || CATENAE_DELAY_LINE_MODE == 3
    constexpr catenae::delay_read                             k_read = catenae::delay_read::truncated;
    constexpr catenae::delay_line_spec<format>::fraction_type k_fraction{};
#elif CATENAE_DELAY_LINE_MODE == 1 || CATENAE_DELAY_LINE_MODE == 4
    constexpr catenae::delay_read k_read = catenae::delay_read::linear;
#else
    constexpr catenae::delay_read k_read = catenae::delay_read::hermite;
#endif
#if CATENAE_DELAY_LINE_MODE != 0 && CATENAE_DELAY_LINE_MODE != 3
    // 0.37 of a frame: the value, or its Q0.32 word.
#if CATENAE_DELAY_LINE_FORMAT == 0
    constexpr catenae::delay_line_spec<format>::fraction_type k_fraction = 0.37f;
#else
    constexpr catenae::delay_line_spec<format>::fraction_type k_fraction = 1589137900u;
#endif
#endif

    using line = catenae::delay_line<format, 2, k_read>;

    constexpr std::uint32_t k_fade  = CATENAE_DELAY_LINE_MODE >= 3 ? 0x7FFFFFFFu : 0u;
    constexpr auto          k_rest  = *line::from_spec({4800, k_fraction, 9600, k_fade});
    constexpr auto          k_first = *line::design_type::from_spec({4700, k_fraction, 9600, k_fade});
    constexpr auto          k_then  = *line::design_type::from_spec({4600, k_fraction, 9600, k_fade});

    CATENAE_CONSTINIT auto s_path = catenae::chain(k_rest);

    CATENAE_CONSTINIT catenae::memory_of<catenae::chain<line>> s_memory{};
    CATENAE_CONSTINIT std::array<word, k_rest.backing_size()> s_line{};
#endif

} // namespace


// The counted region: callgrind's --toggle-collect names it on the host.
extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    std::uint64_t hash = k_fnv_basis;
#if CATENAE_DELAY_LINE_MODE <= 6
    std::array<word, 2 * k_frames> block{};
    std::uint32_t                  seed = 1;
    s_path.reset(s_memory, catenae::backing<line>(s_line));
    if constexpr (k_mode >= 3) {
        catenae::apply_design<line>(s_path, k_first);
    }
    for (int b = 0; b < k_blocks; ++b) {
        if constexpr (k_mode == 6) {
            if (b == 1) {
                catenae::apply_design<line>(s_path, k_then);
            }
        }
        for (word& v : block) {
            seed = seed * 1664525u + 1013904223u;
            v    = noise_value(seed);
        }
        s_path.process(s_memory, block, block);
        hash = fold(fold(hash, block[0]), block[block.size() - 1]);
    }
#elif CATENAE_DELAY_LINE_FORMAT == 0
    for (const float f : {0.0f, 0.1f, 0.37f, 0.5f, 0.9f}) {
        const volatile float fraction = f; // read at run time: the designer is not folded away
        catenae_call_begin();
        const auto d =
            catenae::delay_line_design<float, catenae::delay_read::hermite>::from_spec({4800, fraction, 9600, 256});
        catenae_call_end();
        hash = d ? fold(fold(hash, d->read().weights[1]), d->deviation()) : hash;
    }
#else
    // The same fractions as Q0.32 words.
    for (const std::uint32_t q : {0u, 429496730u, 1589137900u, 2147483648u, 3865470566u}) {
        const volatile std::uint32_t fraction = q;
        catenae_call_begin();
        const auto d =
            catenae::delay_line_design<format, catenae::delay_read::hermite>::from_spec({4800, fraction, 9600, 256});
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
