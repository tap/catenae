/// @file octaves_main.cpp
/// @brief The units' stages in the ratchet: `octaves_to_frequency` in float and in Q7.24, and
/// `offset` in Q7.24.
//
// Copyright 2026 Timothy Place
//
// One scenario per binary, chosen at compile time (bare-metal targets have no argv):
//
//   catenae_icount_octaves_f32    CATENAE_OCTAVES_KIND=0: octaves_to_frequency<float>
//   catenae_icount_octaves_q7_24  1: octaves_to_frequency<q7_24>, a frequency in q31
//   catenae_icount_offset_q7_24   2: offset<q7_24, 1>, 5 octaves down, saturating
//
// Each scenario runs 1000 buffers of 64 frames of a mono control through its stage as a chain of
// one, the octaves from a linear congruential sequence on [-20, 2), past the ends at 0 octaves
// and above, and folds the first and last value written each buffer into a checksum.

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "call_marker.h"
#include "catenae/catenae.h"
#include "catenae/compiler.h"

#ifndef CATENAE_OCTAVES_KIND
#define CATENAE_OCTAVES_KIND 0
#endif

extern "C" std::uint64_t catenae_host_counted() noexcept;


namespace {

    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;
    constexpr int           k_blocks    = 1000;
    constexpr std::size_t   k_frames    = 64;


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


    /// The next word of a linear congruential sequence.
    std::uint32_t next(std::uint32_t& seed) noexcept {
        seed = seed * 1664525u + 1013904223u;
        return seed;
    }


#if CATENAE_OCTAVES_KIND == 0
    using in_t            = float;
    using out_t           = float;
    constexpr auto k_path = catenae::chain(catenae::octaves_to_frequency<float>{});

    /// Octaves on [-20, 2).
    in_t octaves(std::uint32_t word) noexcept {
        return static_cast<float>(word >> 8) * (22.0f / 16777216.0f) - 20.0f;
    }
#elif CATENAE_OCTAVES_KIND == 1 || CATENAE_OCTAVES_KIND == 2
    using in_t  = std::int32_t;
    using out_t = std::int32_t;
#if CATENAE_OCTAVES_KIND == 1
    constexpr auto k_path = catenae::chain(catenae::octaves_to_frequency<catenae::q7_24>{});
#else
    constexpr auto k_path = catenae::chain(catenae::offset<catenae::q7_24, 1>{-5 * (1 << 24)});
#endif

    /// Octaves on [-20, 2) in Q7.24: 22 octaves of 2^24 words each, from -20.
    in_t octaves(std::uint32_t word) noexcept {
        const auto span = static_cast<std::uint64_t>(22) << 24;
        return static_cast<std::int32_t>((static_cast<std::uint64_t>(word) * span) >> 32) - 20 * (1 << 24);
    }
#else
#error "CATENAE_OCTAVES_KIND: 0 float, 1 Q7.24 or 2 offset in Q7.24"
#endif

    CATENAE_CONSTINIT catenae::memory_of<decltype(k_path)> s_memory{};

} // namespace


// The counted region: callgrind's --toggle-collect names it on the host.
extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    std::uint64_t               hash = k_fnv_basis;
    std::array<in_t, k_frames>  in{};
    std::array<out_t, k_frames> out{};
    std::uint32_t               seed = 1;
    k_path.reset(s_memory.state);
    for (int b = 0; b < k_blocks; ++b) {
        for (in_t& v : in) {
            v = octaves(next(seed));
        }
        k_path.process(s_memory, in, out);
        hash = fold(fold(hash, out[0]), out[k_frames - 1]);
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
