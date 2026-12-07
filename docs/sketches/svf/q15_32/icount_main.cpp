// Copyright 2026 Timothy Place
//
// Throwaway evidence for P1: bench/icount/svf_main.cpp's q15 scenarios with the 32-bit kernel of
// kernel32.h in place of the stage. The same 1000 blocks of 64 stereo frames, the same input
// (half q15's full scale from the same generator), the same Butterworth low-pass words at 0.1
// and 0.05 of the rate (q31's make()'s, which are any fixed format's), the same ramp of 128
// frames set before each block, the same checksum of the samples written.
//
//   SKETCH_H         4 to 8: the bits above full scale
//   SKETCH_SECTIONS  1, 2 or 4
//   SKETCH_RAMP      0 steady, 1 the design at 0.05 and 0.1 by turns before each block
//   SKETCH_HARNESS   1: the input copied to the output, no filter: what the harness itself costs

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "call_marker.h"
#include "kernel32.h"

#ifndef SKETCH_H
#define SKETCH_H 8
#endif
#ifndef SKETCH_SECTIONS
#define SKETCH_SECTIONS 1
#endif
#ifndef SKETCH_RAMP
#define SKETCH_RAMP 0
#endif
#ifndef SKETCH_HARNESS
#define SKETCH_HARNESS 0
#endif

extern "C" std::uint64_t catenae_host_counted() noexcept;

namespace {

    constexpr int           k_blocks    = 1000;
    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;
    constexpr std::uint32_t k_ramp      = 128;

    using stage_t = sketch::stage<2, SKETCH_SECTIONS, SKETCH_H>;

    /// svf_main.cpp's lowpass(): a Butterworth low-pass's words at the corner whose g word is given.
    constexpr stage_t::rows_t lowpass(std::int32_t g) noexcept {
#if SKETCH_SECTIONS == 1
        return {{{g, 94906264, 0, 0, 67108864}}};
#elif SKETCH_SECTIONS == 2
        return {{{g, 124001008, 0, 0, 67108864}, {g, 51362900, 0, 0, 67108864}}};
#elif SKETCH_SECTIONS == 4
        return {{{g, 131638768, 0, 0, 67108864},
                 {g, 111597960, 0, 0, 67108864},
                 {g, 74567376, 0, 0, 67108864},
                 {g, 26184578, 0, 0, 67108864}}};
#else
#error "SKETCH_SECTIONS: 1, 2 or 4"
#endif
    }

    constexpr stage_t::rows_t                  k_at_0_1  = lowpass(21804992);
    [[maybe_unused]] constexpr stage_t::rows_t k_at_0_05 = lowpass(10629000);

    stage_t        s_stage(k_at_0_1, k_ramp);
    stage_t::state s_state{};

    std::int16_t input_of(std::uint32_t seed) noexcept {
        return static_cast<std::int16_t>(static_cast<std::int32_t>(seed / 131072u) - 16384);
    }

} // namespace


extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    std::array<std::int16_t, 64 * 2> in{};
    std::array<std::int16_t, 64 * 2> out{};
    std::uint64_t                    hash = k_fnv_basis;
    std::uint32_t                    seed = 1;
    for (int block = 0; block < k_blocks; ++block) {
        for (std::int16_t& v : in) {
            seed = seed * 1664525u + 1013904223u;
            v    = input_of(seed);
        }
#if SKETCH_RAMP
        s_stage.set_rows(block % 2 == 0 ? k_at_0_05 : k_at_0_1);
#endif
#if SKETCH_HARNESS
        std::memcpy(out.data(), in.data(), sizeof in);
#else
        s_stage.process(s_state, in.data(), out.data(), 64);
#endif
        for (const std::size_t at : {std::size_t{0}, out.size() - 1}) {
            std::uint32_t bits = 0;
            std::memcpy(&bits, &out[at], sizeof(std::int16_t));
            hash ^= bits;
            hash *= k_fnv_prime;
        }
    }
    return hash;
}


int main() {
    s_stage.reset(s_state);
    const std::uint64_t hash = catenae_host_counted();
    const auto          high = static_cast<std::uint32_t>(hash / 4294967296ull);
    const auto          low  = static_cast<std::uint32_t>(hash % 4294967296ull);
    std::printf("CATENAE_ICOUNT_DONE ok=1 checksum=%08" PRIx32 "%08" PRIx32 "\n", high, low);
    return 0;
}
