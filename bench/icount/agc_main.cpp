/// @file agc_main.cpp
/// @brief The leveler in the ratchet: agc<float, 2> unweighted and K-weighted, at the levels and
/// times of examples/leveling_tables.h's programme (guide: Leveling).
//
// Copyright 2026 Timothy Place
//
// One scenario per binary, chosen at compile time (bare-metal targets have no argv):
//
//   catenae_icount_agc_f32     CATENAE_AGC_KIND=0: agc<float, 2>, no weighting, the programme's design
//   catenae_icount_agc_k_f32   1: the programme's leveler, K-weighted (examples/leveling.h)
//
// Each runs 1000 callbacks of 64 stereo frames of noise whose level steps every 8 callbacks
// between -70, -30, -12 and +6 dBFS, as the dynamics family's do (dynamics_main.cpp), so the gain
// holds under the gate and moves above it, and folds the first and last value written each call
// into a checksum.

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "call_marker.h"
#include "catenae/compiler.h"
#include "leveling.h"

#ifndef CATENAE_AGC_KIND
#define CATENAE_AGC_KIND 0
#endif

extern "C" std::uint64_t catenae_host_counted() noexcept;


namespace {

    constexpr int           k_blocks    = 1000;
    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;

#if CATENAE_AGC_KIND == 0
    constexpr auto k_path = catenae::chain(catenae::agc<float, 2>{example::programme_design});
#elif CATENAE_AGC_KIND == 1
    constexpr auto k_path = catenae::chain(
        example::programme_agc_t{example::programme_design, catenae::biquad<float, 2, 2>{example::k_weighting_48k}});
#else
#error "CATENAE_AGC_KIND: 0 unweighted or 1 K-weighted"
#endif
    using path_t = decltype(k_path);

    CATENAE_CONSTINIT catenae::memory_of<path_t> s_memory{};

    /// The levels the input steps through, as amplitudes: -70, -30, -12 and +6 dBFS.
    constexpr std::array<float, 4> k_levels = {3.1622777e-4f, 3.1622777e-2f, 0.25118864f, 1.9952623f};

} // namespace


// The counted region: callgrind's --toggle-collect names it on the host.
extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    std::array<float, 64 * 2> in{};
    std::array<float, 64 * 2> out{};
    std::uint64_t             hash = k_fnv_basis;
    std::uint32_t             seed = 1;
    k_path.reset(s_memory.state);
    for (int block = 0; block < k_blocks; ++block) {
        const float level = k_levels[static_cast<std::size_t>(block / 8) % k_levels.size()];
        for (float& v : in) {
            seed = seed * 1664525u + 1013904223u;
            v    = level * (static_cast<float>(seed >> 8) / 8388608.0f - 1.0f);
        }
        k_path.process(s_memory, in, out);
        for (const std::size_t at : {std::size_t{0}, out.size() - 1}) {
            std::uint32_t bits = 0;
            std::memcpy(&bits, &out[at], sizeof bits);
            hash ^= bits;
            hash *= k_fnv_prime;
        }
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
