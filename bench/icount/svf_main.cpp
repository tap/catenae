/// @file svf_main.cpp
/// @brief The state-variable filter in the ratchet: svf<float, 2, Sections> at one, two and four
/// sections, steady and ramping, beside the recursive family's biquads (recursive_main.cpp).
//
// Copyright 2026 Timothy Place
//
// One scenario per binary, chosen at compile time (bare-metal targets have no argv):
//
//   catenae_icount_svf_<N>        CATENAE_SVF_SECTIONS=N, CATENAE_SVF_RAMP=0: 1000 blocks of 64
//                                 stereo frames through a Butterworth low-pass at 0.1 of N
//                                 sections, its design never changing
//   catenae_icount_svf_ramp_<N>   CATENAE_SVF_RAMP=1: the same, the design set to the low-pass at
//                                 0.05 and at 0.1 by turns before each block, over a ramp of 128
//                                 frames, so every frame ramps
//
// The rows are make()'s at those corners in float; the numbers beside them are its too, and
// nothing here reads them. Each prints a checksum of the samples written.

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "call_marker.h"
#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "catenae/svf.h"

#ifndef CATENAE_SVF_SECTIONS
#define CATENAE_SVF_SECTIONS 1
#endif
#ifndef CATENAE_SVF_RAMP
#define CATENAE_SVF_RAMP 0
#endif

extern "C" std::uint64_t catenae_host_counted() noexcept;


namespace {

    constexpr int           k_blocks    = 1000;
    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;
    constexpr std::uint32_t k_ramp      = 128;

    using design = catenae::svf_design<float, CATENAE_SVF_SECTIONS>;

    // The low-pass at 0.1 of the rate and at 0.05; the steady scenarios read the first alone.
#if CATENAE_SVF_SECTIONS == 1
    constexpr design                  k_at_0_1 = design::from_table({{{0.324919701f, 1.41421354f, 0.0f, 0.0f, 1.0f}}},
                                                                    {2.1762507f, 0.573101759f, 394, 37, 2.09049337e-36f}, k_ramp);
    [[maybe_unused]] constexpr design k_at_0_05 =
        design::from_table({{{0.158384442f, 1.41421354f, 0.0f, 0.0f, 1.0f}}},
                           {4.46449614f, 0.981287479f, 780, 70, 3.09076595e-36f}, k_ramp);
#elif CATENAE_SVF_SECTIONS == 2
    constexpr design k_at_0_1 = design::from_table(
        {{{0.324919701f, 1.84775901f, 0.0f, 0.0f, 1.0f}, {0.324919701f, 0.765366852f, 0.0f, 0.0f, 1.0f}}},
        {4.02118683f, 2.50654411f, 769, 79, 1.83516666e-35f}, k_ramp);
    [[maybe_unused]] constexpr design k_at_0_05 = design::from_table(
        {{{0.158384442f, 1.84775901f, 0.0f, 0.0f, 1.0f}, {0.158384442f, 0.765366852f, 0.0f, 0.0f, 1.0f}}},
        {8.24931335f, 4.33067036f, 1474, 147, 2.50035942e-35f}, k_ramp);
#elif CATENAE_SVF_SECTIONS == 4
    constexpr design                  k_at_0_1 = design::from_table({{{0.324919701f, 1.9615705f, 0.0f, 0.0f, 1.0f},
                                                                      {0.324919701f, 1.66293919f, 0.0f, 0.0f, 1.0f},
                                                                      {0.324919701f, 1.11114049f, 0.0f, 0.0f, 1.0f},
                                                                      {0.324919701f, 0.390180618f, 0.0f, 0.0f, 1.0f}}},
                                                                    {7.88784266f, 7.8188014f, 1579, 205, 5.34408844e-34f}, k_ramp);
    [[maybe_unused]] constexpr design k_at_0_05 =
        design::from_table({{{0.158384442f, 1.9615705f, 0.0f, 0.0f, 1.0f},
                             {0.158384442f, 1.66293919f, 0.0f, 0.0f, 1.0f},
                             {0.158384442f, 1.11114049f, 0.0f, 0.0f, 1.0f},
                             {0.158384442f, 0.390180618f, 0.0f, 0.0f, 1.0f}}},
                           {16.1816101f, 13.8568935f, 2999, 386, 7.77903315e-34f}, k_ramp);
#else
#error "CATENAE_SVF_SECTIONS: 1, 2 or 4"
#endif

    auto s_path  = catenae::chain(catenae::svf<float, 2, CATENAE_SVF_SECTIONS>{k_at_0_1});
    using path_t = decltype(s_path);

    CATENAE_CONSTINIT catenae::memory_of<path_t> s_memory{};

} // namespace


// The counted region: callgrind's --toggle-collect names it on the host.
extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    std::array<float, 64 * 2> in{};
    std::array<float, 64 * 2> out{};
    std::uint64_t             hash = k_fnv_basis;
    std::uint32_t             seed = 1;
    for (int block = 0; block < k_blocks; ++block) {
        for (float& v : in) {
            seed = seed * 1664525u + 1013904223u;
            v    = static_cast<float>(seed / 256u) / 16777216.0f - 0.5f;
        }
#if CATENAE_SVF_RAMP
        catenae::apply_design<0>(s_path, block % 2 == 0 ? k_at_0_05 : k_at_0_1);
#endif
        s_path.process(s_memory, in, out);
        for (const std::size_t at : {std::size_t{0}, out.size() - 1}) {
            std::uint32_t bits = 0;
            std::memcpy(&bits, &out[at], sizeof bits);
            hash ^= bits;
            hash *= k_fnv_prime;
        }
    }
    return hash;
}


int main() {
    s_path.reset(s_memory.state);
    const std::uint64_t hash = catenae_host_counted();
    const auto          high = static_cast<std::uint32_t>(hash / 4294967296ull);
    const auto          low  = static_cast<std::uint32_t>(hash % 4294967296ull);
    std::printf("CATENAE_ICOUNT_DONE ok=1 checksum=%08" PRIx32 "%08" PRIx32 "\n", high, low);
    return 0;
}
