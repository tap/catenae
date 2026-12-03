/// @file stft_q31_main.cpp
/// @brief The fixed-point transform domain in the ratchet: a q31 STFT of 512 every 128 and its
/// inverse, in steady, in a callback, and its worst single callback.
// Copyright 2026 Timothy Place and the catenae contributors
//
// One scenario per binary, chosen at compile time (bare-metal targets have no argv):
//
//   catenae_icount_stft_q31           CATENAE_ICOUNT_BRACKET=0: stft<q31, 512, 128, 1> |
//                                     istft<q31, 512, 128, 1> under the periodic Hann, in steady,
//                                     mono, in 1000 callbacks of 64 frames
//   catenae_icount_callmax_stft_q31   1: each callback bracketed by tools/probe/call_marker.h's
//                                     markers; the count is the worst single callback, one that
//                                     completes a hop (QEMU keys only)
//
// PLAN.md 9.5's region without its gate, in Q31: the fixed forward, the block-floating inverse
// and the integer overlap-add. The input is noise 12 dB below full scale; the checksum folds
// the first and last value each callback writes.
#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <type_traits>

#include "call_marker.h"
#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "catenae/steady.h"
#include "catenae/stft.h"

#ifndef CATENAE_ICOUNT_BRACKET
#define CATENAE_ICOUNT_BRACKET 0
#endif

extern "C" std::uint64_t catenae_host_counted() noexcept;

namespace {

    constexpr int           k_blocks    = 1000;
    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;

    std::uint64_t fold(std::uint64_t hash, std::int32_t value) noexcept {
        hash ^= static_cast<std::uint32_t>(value);
        hash *= k_fnv_prime;
        return hash;
    }

    constexpr auto k_pair = catenae::stft<catenae::q31, 512, 128, 1>{catenae::window::hann}
                            | catenae::istft<catenae::q31, 512, 128, 1>{catenae::window::hann};
    using pair_t            = std::remove_cv_t<decltype(k_pair)>;
    constexpr auto k_region = catenae::chain(catenae::steady<pair_t>{k_pair});
    using region_t          = std::remove_cv_t<decltype(k_region)>;

    CATENAE_CONSTINIT catenae::memory_of<region_t> s_memory{};

} // namespace

// The counted region: callgrind's --toggle-collect names it on the host.
extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    std::array<std::int32_t, 64> in{};
    std::array<std::int32_t, 64> out{};
    std::uint64_t                hash = k_fnv_basis;
    std::uint32_t                seed = 0x6a09e667u;
    k_region.reset(s_memory.state);
    for (int block = 0; block < k_blocks; ++block) {
        for (std::int32_t& v : in) {
            seed ^= seed << 13u;
            seed ^= seed >> 17u;
            seed ^= seed << 5u;
            v = static_cast<std::int32_t>(seed / 4u) - 536870912; // within a quarter of full scale
        }
#if CATENAE_ICOUNT_BRACKET
        catenae_call_begin();
#endif
        k_region.process(s_memory, in, out);
#if CATENAE_ICOUNT_BRACKET
        catenae_call_end();
#endif
        hash = fold(fold(hash, out[0]), out[out.size() - 1]);
    }
    return hash;
}

int main() {
    const std::uint64_t hash = catenae_host_counted();
    // Two 32-bit halves: newlib's <inttypes.h> has no PRIx64.
    const auto high = static_cast<std::uint32_t>(hash / 4294967296ull);
    const auto low  = static_cast<std::uint32_t>(hash % 4294967296ull);
    std::printf("CATENAE_ICOUNT_DONE ok=%d checksum=%08" PRIx32 "%08" PRIx32 "\n", hash != k_fnv_basis ? 1 : 0, high,
                low);
    return 0;
}
