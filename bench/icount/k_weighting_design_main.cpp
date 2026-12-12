/// @file k_weighting_design_main.cpp
/// @brief What one K-weighting's from_spec() costs, in instructions (on the design's card): the
/// worst single call over three rates.
//
// Copyright 2026 Timothy Place
//
// catenae_icount_callmax_design_k_weighting, a callmax_ scenario: every from_spec() is bracketed by
// tools/probe/call_marker.h's markers and the count is the worst single call (QEMU keys only,
// scripts/icount.py). It makes the K-weighting in float at 44.1, 48 and 96 kHz: the inversion,
// the two sections made again, the latency's two scans of 1,025 points and the tails' searches,
// in double; the sections go through an FNV-1a-64 fold, so the checksum is a fingerprint of what
// from_spec() returned. catenae_icount_callmax_design_k_weighting_q31 (CATENAE_K_T=catenae::q31) makes it
// in q31: the same, then the L-infinity scaling, the Q2.30 rounding and the gain shift.

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "call_marker.h"
#include "catenae/loudness_design.h"

#ifndef CATENAE_K_T
#define CATENAE_K_T float
#endif

extern "C" std::uint64_t catenae_host_counted() noexcept;


namespace {

    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;

} // namespace


// The counted region: callgrind's --toggle-collect names it on the host.
extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    std::uint64_t hash = k_fnv_basis;
    for (const double rate : {44100.0, 48000.0, 96000.0}) {
        catenae_call_begin();
        const auto d = catenae::k_weighting_design<CATENAE_K_T>::from_spec(catenae::loudness_spec{rate});
        catenae_call_end();
        if (d) {
            std::array<unsigned char, sizeof(d->table())> bytes{};
            std::memcpy(bytes.data(), &d->table(), bytes.size());
            for (const unsigned char b : bytes) {
                hash ^= b;
                hash *= k_fnv_prime;
            }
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
