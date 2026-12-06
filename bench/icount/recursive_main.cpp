/// @file recursive_main.cpp
/// @brief The recursive family in the ratchet: the order-4 Butterworth from its table and a
/// gain, stereo, as the recursive probe's path (bench/probe/recursive_probe.cpp); and the same
/// cascade in q15 and q31 from their tables (bench/probe/recursive_fixed_probe.cpp); and the float
/// path with `ramped_butterworth` where `butterworth` was, at rest and with every frame in a ramp.
//
// Copyright 2026 Timothy Place
//
// One scenario per binary, chosen at compile time (bare-metal targets have no argv):
//
//   catenae_icount_recursive      CATENAE_RECURSIVE_KIND=0: 1000 blocks of 64 stereo frames
//                                 through butterworth<float, 2, 4> and gain<float, 2>
//   catenae_icount_recursive_q15  1: through butterworth<q15, 2, 4> alone
//   catenae_icount_recursive_q31  2: through butterworth<q31, 2, 4> alone
//   catenae_icount_ramped_biquad_rest  3: the float path with ramped_butterworth<float, 2, 4>, its
//                                 filter never changed: `recursive`'s output, bit for bit
//   catenae_icount_ramped_biquad_ramp  4: the same, a ramp of 64 frames and a new filter set
//                                 before every block, the table's and the cutoff an octave
//                                 below by turns: every frame is a ramp's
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
#include "catenae/ramped_biquad.h"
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
#elif CATENAE_RECURSIVE_KIND == 3 || CATENAE_RECURSIVE_KIND == 4
    using value_type  = float;
    using ramped_type = catenae::ramped_butterworth<float, 2, 4>;
    constexpr auto k_path =
        catenae::chain(ramped_type{example::lowpass_at_0_1, 64}) | catenae::gain<float, 2>{0.5f, 32};
#else
#error "CATENAE_RECURSIVE_KIND: 0 float with a gain, 1 Q15, 2 Q31, 3 ramped at rest or 4 ramping"
#endif
    using path_t = decltype(k_path);

#if CATENAE_RECURSIVE_KIND == 4
    /// The order-4 Butterworth at 0.05, the filter each ramp leaves for or comes back from: its
    /// rows and numbers as `butterworth_design<float, 4>::make(0.05)` printed them on the hosted
    /// Linux build (GCC 13, glibc), in hexadecimal, as `examples/lowpass_table.h`'s were.
    constexpr auto k_lowpass_at_0_05 = catenae::biquad_design<float, 2>::from_table(
        {{{0x1.37e642p-6f, 0x1.37e642p-5f, 0x1.37e642p-6f, -0x1.7acbeep+0f, 0x1.1c94a4p-1f},
          {0x1.668b88p-6f, 0x1.668b88p-5f, 0x1.668b88p-6f, -0x1.b37266p+0f, 0x1.93b63cp-1f}}},
        {0x1.07fa62p+3f, 0x1.159c9p+2f, 1504, 138, 0x1p-118f});
#endif

    CATENAE_CONSTINIT catenae::memory_of<path_t> s_memory{};

} // namespace


// The counted region: callgrind's --toggle-collect names it on the host.
extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    std::array<value_type, 64 * 2> in{};
    std::array<value_type, 64 * 2> out{};
    std::uint64_t                  hash = k_fnv_basis;
    std::uint32_t                  seed = 1;
#if CATENAE_RECURSIVE_KIND == 4
    auto  path   = k_path; // a copy, whose filter each block sets
    auto& filter = path.stage<ramped_type>();
#endif
    for (int block = 0; block < k_blocks; ++block) {
        for (value_type& v : in) {
            seed = seed * 1664525u + 1013904223u;
#if CATENAE_RECURSIVE_KIND == 0 || CATENAE_RECURSIVE_KIND >= 3
            v = static_cast<float>(seed / 256u) / 16777216.0f - 0.5f;
#else
            // Half scale: seed's top bits, signed, over 2 (q31) or 2^17 (q15).
            v = catenae_bench::as_sample<value_type>(static_cast<std::int32_t>(seed)
                                                     / (CATENAE_RECURSIVE_KIND == 1 ? 131072 : 2));
#endif
        }
#if CATENAE_RECURSIVE_KIND == 4
        filter.set_design(filter.design().with_filter(block % 2 == 0 ? k_lowpass_at_0_05 : example::lowpass_at_0_1));
        path.process(s_memory, in, out);
#else
        k_path.process(s_memory, in, out);
#endif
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
