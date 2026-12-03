/// @file gain_mix_main.cpp
/// @brief Gain and mix in q31 in the ratchet: a gain into a mid/side matrix, each ramping when
/// it changes, stereo (guide: Edges).
// Copyright 2026 Timothy Place and the catenae contributors
//
//   catenae_icount_gain_mix_q31
//
// Runs 1000 callbacks of 64 stereo frames of integer noise at a quarter of full scale through
// gain<q31, 2> | mix<q31, 2, 2>. Every 16 callbacks the gain's level and the matrix change, each
// ramping over 64 frames, so a quarter of the frames run a ramp: the level between 0.5 and 1.5
// in Q4.27, the matrix between left/right (identity) and mid/side (one half each, Q1.30). The
// first and last value written each call fold into a checksum.
#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <type_traits>

#include "call_marker.h"
#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "catenae/gain.h"
#include "catenae/mix.h"

extern "C" std::uint64_t catenae_host_counted() noexcept;

namespace {

    constexpr int           k_blocks    = 1000;
    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;

    using mix_t = catenae::mix<catenae::q31, 2, 2>;
    /// Left and right as they are; and mid, then side, at one half each (Q1.30).
    constexpr mix_t::matrix_type k_identity = {1073741824, 0, 0, 1073741824};
    constexpr mix_t::matrix_type k_mid_side = {536870912, 536870912, 536870912, -536870912};
    /// The gain's two levels in Q4.27.
    constexpr std::int32_t k_low  = 67108864;  // 0.5
    constexpr std::int32_t k_high = 201326592; // 1.5

    auto s_path  = catenae::chain(catenae::gain<catenae::q31, 2>{k_low, 64}) | mix_t{k_identity, 64};
    using path_t = decltype(s_path);

    CATENAE_CONSTINIT catenae::memory_of<path_t> s_memory{};

} // namespace

// The counted region: callgrind's --toggle-collect names it on the host.
extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    std::array<std::int32_t, 64 * 2> in{};
    std::array<std::int32_t, 64 * 2> out{};
    std::uint64_t                    hash = k_fnv_basis;
    std::uint32_t                    seed = 1;
    s_path.reset(s_memory.state);
    for (int block = 0; block < k_blocks; ++block) {
        if (block % 16 == 0) {
            const bool odd = (block / 16) % 2 == 1;
            s_path.stage<0>().set_design(s_path.stage<0>().design().with_level(odd ? k_high : k_low));
            s_path.stage<1>().set_design(s_path.stage<1>().design().with_matrix(odd ? k_mid_side : k_identity));
        }
        for (std::int32_t& v : in) {
            seed = seed * 1664525u + 1013904223u;
            v    = static_cast<std::int32_t>(seed) / 4;
        }
        s_path.process(s_memory, in, out);
        for (const std::size_t at : {std::size_t{0}, out.size() - 1}) {
            hash ^= static_cast<std::uint32_t>(out[at]);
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
