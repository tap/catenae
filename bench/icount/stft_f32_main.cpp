/// @file stft_f32_main.cpp
/// @brief A segment of the FFT's set in the ratchet: a float STFT of 960 every 480 and its
/// inverse, in steady, in a callback.
//
// Copyright 2026 Timothy Place
//
// One scenario per binary, chosen at compile time (bare-metal targets have no argv):
//
//   catenae_icount_stft_f32_960   stft<float, 960, 480, 1> | istft<float, 960, 480, 1> under the
//                                 periodic Hann, in steady, mono, in 1000 callbacks of 64 frames
//
// 20 ms at 48 kHz by a hop of half: the forward and the inverse at 960 on the own float engine,
// the windowing and the overlap-add. The input is noise 12 dB below full scale; the checksum
// folds the first and last value each callback writes.

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "call_marker.h"
#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "catenae/steady.h"
#include "catenae/stft.h"

extern "C" std::uint64_t catenae_host_counted() noexcept;


namespace {

    constexpr int           k_blocks    = 1000;
    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;

    std::uint64_t fold(std::uint64_t hash, float value) noexcept {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &value, sizeof bits);
        hash ^= bits;
        hash *= k_fnv_prime;
        return hash;
    }

    constexpr auto k_pair = catenae::stft<float, 960, 480, 1>{catenae::window::hann}
                            | catenae::istft<float, 960, 480, 1>{catenae::window::hann};
    using pair_t            = decltype(k_pair);
    constexpr auto k_region = catenae::chain(catenae::steady{k_pair});
    using region_t          = decltype(k_region);

    CATENAE_CONSTINIT catenae::memory_of<region_t> s_memory{};

} // namespace


// The counted region: callgrind's --toggle-collect names it on the host.
extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    std::array<float, 64> in{};
    std::array<float, 64> out{};
    std::uint64_t         hash = k_fnv_basis;
    std::uint32_t         seed = 0x6a09e667u;
    k_region.reset(s_memory.state);
    for (int block = 0; block < k_blocks; ++block) {
        for (float& v : in) {
            seed ^= seed << 13u;
            seed ^= seed >> 17u;
            seed ^= seed << 5u;
            v = static_cast<float>(static_cast<std::int32_t>(seed / 4u) - 536870912) / 2147483648.0f; // a quarter
        }
        k_region.process(s_memory, in, out);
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
