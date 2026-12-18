/// @file codec_path_main.cpp
/// @brief The codec path of the guide's Fixed point in the ratchet: a 20 Hz high-pass and a gain
/// between a codec's 24-bit words, stereo, in q31 and in float (examples/fixed_point.h).
//
// Copyright 2026 Timothy Place
//
// One scenario per binary, chosen at compile time (bare-metal targets have no argv):
//
//   catenae_icount_codec_path_q31  CATENAE_CODEC_PATH_KIND=0: example::codec_path_q31, every
//                                  stage in q31
//   catenae_icount_codec_path_f32  1: example::codec_path, the words converted to float and back
//
// Each runs 1000 callbacks of 64 stereo frames, 24 bits at the top of little-endian 32-bit
// words, of integer noise at a quarter of full scale, and folds every word written into a
// checksum. The q31 path is integers from end to end, so its checksum is one on every key.

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>

#include "call_marker.h"
#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "fixed_point.h"

#ifndef CATENAE_CODEC_PATH_KIND
#define CATENAE_CODEC_PATH_KIND 0
#endif

extern "C" std::uint64_t catenae_host_counted() noexcept;


namespace {

    constexpr int           k_blocks    = 1000;
    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;

#if CATENAE_CODEC_PATH_KIND == 0
    constexpr auto k_path = example::codec_path_q31;
#elif CATENAE_CODEC_PATH_KIND == 1
    constexpr auto k_path = example::codec_path;
#else
#error "CATENAE_CODEC_PATH_KIND: 0 q31 or 1 float"
#endif

    CATENAE_CONSTINIT catenae::memory_of<decltype(k_path)> s_memory{};

} // namespace


// The counted region: callgrind's --toggle-collect names it on the host.
extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    std::array<std::byte, 64 * 8> in{};
    std::array<std::byte, 64 * 8> out{};
    std::uint64_t                 hash = k_fnv_basis;
    std::uint32_t                 seed = 1;
    k_path.reset(s_memory.state);
    for (int block = 0; block < k_blocks; ++block) {
        for (std::size_t at = 0; at < in.size(); at += 4) {
            seed                     = seed * 1664525u + 1013904223u;
            const std::uint32_t word = static_cast<std::uint32_t>(static_cast<std::int32_t>(seed) / 4) & 0xFFFFFF00u;
            for (unsigned b = 0; b < 4; ++b) {
                in[at + b] = static_cast<std::byte>((word >> (8u * b)) & 0xFFu);
            }
        }
        k_path.process(s_memory, in, out);
        for (const std::byte b : out) {
            hash = (hash ^ std::to_integer<std::uint64_t>(b)) * k_fnv_prime;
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
