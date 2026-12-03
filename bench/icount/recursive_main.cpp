/// @file recursive_main.cpp
/// @brief The recursive family in the ratchet: the order-4 Butterworth from its table and a
/// gain, stereo, as the recursive probe's path (bench/probe/recursive_probe.cpp); and the same
/// cascade in q15 and q31 from their tables (bench/probe/recursive_fixed_probe.cpp).
// Copyright 2026 Timothy Place and the catenae contributors
//
// One scenario per binary, chosen at compile time (bare-metal targets have no argv):
//
//   catenae_icount_recursive      CATENAE_RECURSIVE_KIND=0: 1000 blocks of 64 stereo frames
//                                 through butterworth<float, 2, 4> and gain<float, 2>
//   catenae_icount_recursive_q15  1: through butterworth<q15, 2, 4> alone
//   catenae_icount_recursive_q31  2: through butterworth<q31, 2, 4> alone
//
// Each prints a checksum of the samples written.
#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <type_traits>

#include "as_sample.h"
#include "call_marker.h"
#include "catenae/biquad.h"
#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "catenae/gain.h"
#include "lowpass_table.h"

#ifndef CATENAE_RECURSIVE_KIND
#define CATENAE_RECURSIVE_KIND 0
#endif

extern "C" std::uint64_t catenae_host_counted() noexcept;

namespace {

    constexpr int           k_blocks    = 1000;
    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;

#if CATENAE_RECURSIVE_KIND == 0
    using value_type = float;
    constexpr auto k_path =
        catenae::chain(catenae::butterworth<float, 2, 4>{example::lowpass_at_0_1}) | catenae::gain<float, 2>{0.5f, 32};
#elif CATENAE_RECURSIVE_KIND == 1
    using value_type      = std::int16_t;
    constexpr auto k_path = catenae::chain(catenae::butterworth<catenae::q15, 2, 4>{example::lowpass_at_0_1_q15});
#elif CATENAE_RECURSIVE_KIND == 2
    using value_type      = std::int32_t;
    constexpr auto k_path = catenae::chain(catenae::butterworth<catenae::q31, 2, 4>{example::lowpass_at_0_1_q31});
#else
#error "CATENAE_RECURSIVE_KIND: 0 float with a gain, 1 Q15 or 2 Q31"
#endif
    using path_t = std::remove_cv_t<decltype(k_path)>;

    CATENAE_CONSTINIT catenae::memory_of<path_t> s_memory{};

} // namespace

// The counted region: callgrind's --toggle-collect names it on the host.
extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    std::array<value_type, 64 * 2> in{};
    std::array<value_type, 64 * 2> out{};
    std::uint64_t                  hash = k_fnv_basis;
    std::uint32_t                  seed = 1;
    for (int block = 0; block < k_blocks; ++block) {
        for (value_type& v : in) {
            seed = seed * 1664525u + 1013904223u;
#if CATENAE_RECURSIVE_KIND == 0
            v = static_cast<float>(seed / 256u) / 16777216.0f - 0.5f;
#else
            // Half scale: seed's top bits, signed, over 2 (q31) or 2^17 (q15).
            v = catenae_bench::as_sample<value_type>(static_cast<std::int32_t>(seed)
                                                     / (CATENAE_RECURSIVE_KIND == 1 ? 131072 : 2));
#endif
        }
        k_path.process(s_memory, in, out);
        for (const std::size_t at : {std::size_t{0}, out.size() - 1}) {
            std::uint32_t bits = 0;
            std::memcpy(&bits, &out[at], sizeof(value_type));
            hash ^= bits;
            hash *= k_fnv_prime;
        }
    }
    return hash;
}

int main() {
    k_path.reset(s_memory.state);
    const std::uint64_t hash = catenae_host_counted();
    const auto          high = static_cast<std::uint32_t>(hash / 4294967296ull);
    const auto          low  = static_cast<std::uint32_t>(hash % 4294967296ull);
    std::printf("CATENAE_ICOUNT_DONE ok=1 checksum=%08" PRIx32 "%08" PRIx32 "\n", high, low);
    return 0;
}
