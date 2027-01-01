/// @file recursive_main.cpp
/// @brief The recursive family in the ratchet: the order-4 Butterworth from its table and a
/// gain, stereo, as the recursive probe's path (bench/probe/recursive_probe.cpp); and the same
/// cascade in q15 and q31 from their tables (bench/probe/recursive_fixed_probe.cpp), unchecked and
/// saturating; and the float path, and the q15 and q31 cascades, with `ramped_butterworth` where
/// `butterworth` was, at rest and with every frame in a ramp.
//
// Copyright 2026 Timothy Place
//
// One scenario per binary, chosen at compile time (bare-metal targets have no argv):
//
//   catenae_icount_recursive      CATENAE_RECURSIVE_KIND=0: 1000 buffers of 64 stereo frames
//                                 through butterworth<float, 2, 4> and gain<float, 2>
//   catenae_icount_recursive_q15  1: through butterworth<q15, 2, 4> alone
//   catenae_icount_recursive_q31  2: through butterworth<q31, 2, 4> alone
//   catenae_icount_ramped_biquad_rest  3: the float path with ramped_butterworth<float, 2, 4>, its
//                                 filter never changed: `recursive`'s output, bit for bit
//   catenae_icount_ramped_biquad_ramp  4: the same, a ramp of 64 frames and a new filter set
//                                 before every buffer, the table's and the cutoff an octave
//                                 below by turns: every frame is a ramp's
//   catenae_icount_recursive_q15_saturating  5: butterworth<q15, 2, 4, saturates> alone, whose
//                                 joints stay in their word: `recursive_q15`'s output, bit for bit
//   catenae_icount_recursive_q31_saturating  6: the same in q31: `recursive_q31`'s output
//   catenae_icount_ramped_biquad_rest_q15  7: ramped_butterworth<q15, 2, 4> alone, its filter never
//                                 changed: `recursive_q15`'s output, bit for bit
//   catenae_icount_ramped_biquad_ramp_q15  8: the same, ramping as kind 4 does
//   catenae_icount_ramped_biquad_rest_q31  9: ramped_butterworth<q31, 2, 4> at rest: `recursive_q31`'s
//   catenae_icount_ramped_biquad_ramp_q31  10: the same, ramping as kind 4 does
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
#elif CATENAE_RECURSIVE_KIND == 5
    using value_type      = std::int16_t;
    constexpr auto k_path = catenae::chain(
        catenae::butterworth<catenae::q15, 2, 4, catenae::biquad_overflow::saturates>{example::lowpass_at_0_1_q15});
#elif CATENAE_RECURSIVE_KIND == 6
    using value_type      = std::int32_t;
    constexpr auto k_path = catenae::chain(
        catenae::butterworth<catenae::q31, 2, 4, catenae::biquad_overflow::saturates>{example::lowpass_at_0_1_q31});
#elif CATENAE_RECURSIVE_KIND == 7 || CATENAE_RECURSIVE_KIND == 8
    using value_type      = std::int16_t;
    using ramped_type     = catenae::ramped_butterworth<catenae::q15, 2, 4>;
    constexpr auto k_path = catenae::chain(ramped_type{example::lowpass_at_0_1_q15, 64});
#elif CATENAE_RECURSIVE_KIND == 9 || CATENAE_RECURSIVE_KIND == 10
    using value_type      = std::int32_t;
    using ramped_type     = catenae::ramped_butterworth<catenae::q31, 2, 4>;
    constexpr auto k_path = catenae::chain(ramped_type{example::lowpass_at_0_1_q31, 64});
#else
#error "CATENAE_RECURSIVE_KIND: 0 to 10, as the list above names them"
#endif
    using path_t = decltype(k_path);

#if CATENAE_RECURSIVE_KIND == 4
    /// The order-4 Butterworth at 0.05, the filter each ramp leaves for or comes back from: its
    /// rows and numbers as `butterworth_design<float, 4>::from_spec(butterworth_spec{0.05})`
    /// printed them on the hosted Linux build (GCC 13, glibc), in hexadecimal, as
    /// `examples/lowpass_table.h`'s were.
    constexpr auto k_lowpass_at_0_05 = catenae::biquad_design<float, 2>::from_table(
        {{{0x1.37e642p-6f, 0x1.37e642p-5f, 0x1.37e642p-6f, -0x1.7acbeep+0f, 0x1.1c94a4p-1f},
          {0x1.668b88p-6f, 0x1.668b88p-5f, 0x1.668b88p-6f, -0x1.b37266p+0f, 0x1.93b63cp-1f}}},
        {0x1.07fa64p+3f, 0x1.1529a6p+2f, 1504, 138, 0x1.ac4cb2p-117f});
#elif CATENAE_RECURSIVE_KIND == 8 || CATENAE_RECURSIVE_KIND == 10
    /// The same filter in q15 or q31, as `butterworth_design<q15, 4>::from_spec(butterworth_spec{0.05})`
    /// and the q31 one gave it on the hosted Linux build (GCC 13, glibc): its sections scaled and rounded to
    /// Q2.30, no gain shift, its exact tail 202 frames in q15 and 384 in q31.
    constexpr auto k_lowpass_at_0_05 = catenae::biquad_design<ramped_type::input_port::format, 2>::from_table(
        {{{20440642, 40881285, 20440643, -1588788093, 596808838},
          {23497607, 46995214, 23497607, -1826396544, 846645149}}},
        {0x1.07fa62p+3f, 0x1.1529bp+2f, CATENAE_RECURSIVE_KIND == 8 ? 202u : 384u, 138, 0.0f});
#endif

    CATENAE_CONSTINIT catenae::memory_of<path_t> s_memory{};

} // namespace


// The counted region: callgrind's --toggle-collect names it on the host.
extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    std::array<value_type, 64 * 2> in{};
    std::array<value_type, 64 * 2> out{};
    std::uint64_t                  hash = k_fnv_basis;
    std::uint32_t                  seed = 1;
#if CATENAE_RECURSIVE_KIND == 4 || CATENAE_RECURSIVE_KIND == 8 || CATENAE_RECURSIVE_KIND == 10
    auto  path   = k_path; // a copy, whose filter each buffer sets
    auto& filter = path.stage<ramped_type>();
#endif
    for (int block = 0; block < k_blocks; ++block) {
        for (value_type& v : in) {
            seed = seed * 1664525u + 1013904223u;
#if CATENAE_RECURSIVE_KIND == 0 || CATENAE_RECURSIVE_KIND == 3 || CATENAE_RECURSIVE_KIND == 4
            v = static_cast<float>(seed / 256u) / 16777216.0f - 0.5f;
#else
            // Half scale: seed's top bits, signed, over 2 (q31) or 2^17 (q15).
            v = catenae_bench::as_sample<value_type>(static_cast<std::int32_t>(seed)
                                                     / (sizeof(value_type) == 2 ? 131072 : 2));
#endif
        }
#if CATENAE_RECURSIVE_KIND == 4
        filter.set_design(filter.design().with_filter(block % 2 == 0 ? k_lowpass_at_0_05 : example::lowpass_at_0_1));
        path.process(s_memory, in, out);
#elif CATENAE_RECURSIVE_KIND == 8
        filter.set_design(
            filter.design().with_filter(block % 2 == 0 ? k_lowpass_at_0_05 : example::lowpass_at_0_1_q15));
        path.process(s_memory, in, out);
#elif CATENAE_RECURSIVE_KIND == 10
        filter.set_design(
            filter.design().with_filter(block % 2 == 0 ? k_lowpass_at_0_05 : example::lowpass_at_0_1_q31));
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
