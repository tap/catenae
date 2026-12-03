/// @file async_main.cpp
/// @brief The asynchronous converter in the ratchet: a stereo converter on the balanced bank,
/// a callback's push and pull at one clock (catenae/async.h).
// Copyright 2026 Timothy Place and the catenae contributors
//
// One scenario per binary, chosen at compile time (bare-metal targets have no argv):
//
//   catenae_icount_async_f32          CATENAE_ASYNC_KIND=0: async<float, 2, 1024, 200, 64>, 64 stereo
//                                     frames pushed and 64 pulled a callback, 1000 callbacks
//   catenae_icount_async_q15          1: the same in Q15
//   catenae_icount_async_q31          2: the same in Q31
//   catenae_icount_callmax_async_pull 3: the float converter, its worst single pull (QEMU keys only)
//
// The first callbacks fill it; it pays out from then on. Each prints a checksum of the first and
// last value pulled each callback.
#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "call_marker.h"
#include "catenae/async.h"
#include "catenae/compiler.h"

#ifndef CATENAE_ASYNC_KIND
#define CATENAE_ASYNC_KIND 0
#endif

extern "C" std::uint64_t catenae_host_counted() noexcept;

namespace {

    constexpr int           k_blocks    = 1000;
    constexpr std::size_t   k_frames    = 64;
    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;

#if CATENAE_ASYNC_KIND == 1
    using link_t = catenae::async<catenae::q15, 2, 1024, 200, 64>;
#elif CATENAE_ASYNC_KIND == 2
    using link_t = catenae::async<catenae::q31, 2, 1024, 200, 64>;
#elif CATENAE_ASYNC_KIND == 0 || CATENAE_ASYNC_KIND == 3
    using link_t = catenae::async<float, 2, 1024, 200, 64>;
#else
#error "CATENAE_ASYNC_KIND: 0 float, 1 Q15, 2 Q31, 3 the float pull's worst call"
#endif

    using value = link_t::sink_port::value_type;

    constexpr link_t  k_link{};
    CATENAE_CONSTINIT link_t::state s_state{};

    /// A value from 24 random bits, about -0.5 to 0.5 of full scale.
    value sample(std::uint32_t bits) noexcept {
#if CATENAE_ASYNC_KIND == 1
        return static_cast<std::int16_t>(static_cast<std::int32_t>(bits >> 9) - 16384);
#elif CATENAE_ASYNC_KIND == 2
        return (static_cast<std::int32_t>(bits) - 8388608) * 128;
#else
        return static_cast<float>(bits) / 16777216.0f - 0.5f;
#endif
    }

} // namespace

// The counted region: callgrind's --toggle-collect names it on the host.
extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    std::array<value, k_frames * 2> in{};
    std::array<value, k_frames * 2> out{};
    std::uint64_t                   hash = k_fnv_basis;
    std::uint32_t                   seed = 1;
    for (int block = 0; block < k_blocks; ++block) {
        for (value& v : in) {
            seed = seed * 1664525u + 1013904223u;
            v    = sample(seed / 256u);
        }
        static_cast<void>(k_link.push(s_state, catenae::span<const value>(in)));
#if CATENAE_ASYNC_KIND == 3
        catenae_call_begin();
#endif
        static_cast<void>(k_link.pull(s_state, catenae::span<value>(out)));
#if CATENAE_ASYNC_KIND == 3
        catenae_call_end();
#endif
        for (const std::size_t at : {std::size_t{0}, out.size() - 1}) {
            std::uint64_t bits = 0;
            std::memcpy(&bits, &out[at], sizeof out[at]);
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
