/// @file generators_main.cpp
/// @brief The generators in the ratchet: a tone, white noise and pink noise at the head of a
/// chain, a pilot tone added under a programme, and what the pink noise's from_spec() costs (guide:
/// Test signals).
//
// Copyright 2026 Timothy Place
//
// One scenario per binary, chosen at compile time (bare-metal targets have no argv):
//
//   catenae_icount_tone_f32                    CATENAE_GENERATOR_KIND=0: emit{tone<float, 2>}, 1 kHz
//                                              at 48 kHz and an amplitude of 0.5
//   catenae_icount_noise_f32                   1: emit{noise<float, 2>}, its own seed
//   catenae_icount_pink_noise_f32              2: examples/test_signals.h's source, pink noise at
//                                              its default design and then a gain
//   catenae_icount_pilot_f32                   3: examples/test_signals.h's pilot under a programme
//                                              of noise
//   catenae_icount_callmax_design_pink_noise   4: the worst single pink_noise_design<float>::from_spec()
//
// The first four run 1000 callbacks of 64 stereo frames, in place, and fold the first and last
// value written each call into a checksum; the generators' clock is a buffer of zeros, and the
// pilot's programme is noise from a linear congruential sequence. The fifth makes six designs,
// RMS levels from 0.01 to 0.5 at crest factors of 3 and 12 dB, each call bracketed by
// tools/probe/call_marker.h's markers, and folds their numbers into the checksum.

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "call_marker.h"
#include "catenae/compiler.h"
#include "test_signals.h"

#ifndef CATENAE_GENERATOR_KIND
#define CATENAE_GENERATOR_KIND 0
#endif

extern "C" std::uint64_t catenae_host_counted() noexcept;


namespace {

    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;

    /// `hash` with `value`'s bytes folded in, FNV-1a-64.
    template <typename T>
    std::uint64_t fold(std::uint64_t hash, const T& value) noexcept {
        std::array<unsigned char, sizeof(T)> bytes{};
        std::memcpy(bytes.data(), &value, sizeof(T));
        for (const unsigned char b : bytes) {
            hash ^= b;
            hash *= k_fnv_prime;
        }
        return hash;
    }

#if CATENAE_GENERATOR_KIND <= 3
    constexpr int k_blocks = 1000;

#if CATENAE_GENERATOR_KIND == 0
    constexpr auto k_path = catenae::chain(catenae::emit{catenae::tone<float, 2>{1000.0 / 48000.0, 0.5f}});
#elif CATENAE_GENERATOR_KIND == 1
    constexpr auto k_path = catenae::chain(catenae::emit{catenae::noise<float, 2>{}});
#elif CATENAE_GENERATOR_KIND == 2
    constexpr auto k_path = example::noise_source;
#else
    constexpr auto k_path = example::with_pilot;
#endif
    using path_t = decltype(k_path);

    CATENAE_CONSTINIT catenae::memory_of<path_t> s_memory{};
#elif CATENAE_GENERATOR_KIND != 4
#error "CATENAE_GENERATOR_KIND: 0 tone, 1 noise, 2 pink noise, 3 the pilot or 4 the pink noise's from_spec()"
#endif

} // namespace


// The counted region: callgrind's --toggle-collect names it on the host.
extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    std::uint64_t hash = k_fnv_basis;
#if CATENAE_GENERATOR_KIND <= 3
    std::array<float, 64 * 2> block{};
#if CATENAE_GENERATOR_KIND == 3
    std::uint32_t seed = 1;
#endif
    k_path.reset(s_memory.state);
    for (int b = 0; b < k_blocks; ++b) {
#if CATENAE_GENERATOR_KIND == 3
        for (float& v : block) {
            seed = seed * 1664525u + 1013904223u;
            v    = 0.25f * (static_cast<float>(seed >> 8) / 8388608.0f - 1.0f);
        }
#else
        block.fill(0.0f);
#endif
        k_path.process(s_memory, block, block);
        hash = fold(fold(hash, block[0]), block[block.size() - 1]);
    }
#else
    for (const double rms : {0.01, 0.1, 0.5}) {
        for (const double crest_db : {3.0, 12.0}) {
            catenae_call_begin();
            const auto d = catenae::pink_noise_design<float>::from_spec(catenae::pink_noise_spec{rms, crest_db});
            catenae_call_end();
            hash = d ? fold(fold(hash, d->gain()), d->peak()) : hash;
        }
    }
#endif
    return hash;
}


int main() {
    const std::uint64_t hash = catenae_host_counted();
    const auto          high = static_cast<std::uint32_t>(hash / 4294967296ull);
    const auto          low  = static_cast<std::uint32_t>(hash % 4294967296ull);
    std::printf("CATENAE_ICOUNT_DONE ok=1 checksum=%08" PRIx32 "%08" PRIx32 "\n", high, low);
    return 0;
}
