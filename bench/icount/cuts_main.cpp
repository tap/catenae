/// @file cuts_main.cpp
/// @brief A cut of an odd order in the ratchet: the order-3 Butterworth high-pass from its table,
/// stereo, its first section a pole alone, at rest and with every frame in a ramp.
//
// Copyright 2026 Timothy Place
//
// One scenario per binary, chosen at compile time (bare-metal targets have no argv):
//
//   catenae_icount_cut_f32       CATENAE_CUTS_KIND=0: 1000 buffers of 64 stereo frames through
//                                butterworth<float, 2, 3>, a high-pass at 0.1
//   catenae_icount_cut_ramp_f32  1: through ramped_butterworth<float, 2, 3>, a ramp of 64 frames and a
//                                new filter set before every buffer, the table's and the cutoff an
//                                octave below by turns: every frame is a ramp's
//   catenae_icount_cut_q31       2: kind 0 in q31
//   catenae_icount_cut_ramp_q31  3: kind 1 in q31
//
// Each prints a checksum of the samples written.

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "call_marker.h"
#include "catenae/biquad.h"
#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "catenae/ramped_biquad.h"

#ifndef CATENAE_CUTS_KIND
#define CATENAE_CUTS_KIND 0
#endif

extern "C" std::uint64_t catenae_host_counted() noexcept;


namespace {

    constexpr int           k_blocks    = 1000;
    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;

    // The two designs as `butterworth_design<S, 3>::from_spec({f, butterworth_response::highpass})` gave
    // them on the hosted Linux build (GCC 13, glibc): their rows, then their numbers.
#if CATENAE_CUTS_KIND <= 1
    using value_type = float;
    using design     = catenae::biquad_design<float, 2>;

    constexpr design k_highpass_at_0_1 =
        design::from_table({{{0x1.827042p-1f, -0x1.827042p-1f, 0.0f, -0x1.04e086p-1f, 0.0f},
                             {0x1.65eb3p-1f, -0x1.65eb3p+0f, 0x1.65eb3p-1f, -0x1.4021d8p+0f, 0x1.17690cp-1f}}},
                           {0x1.4cb7bep-2f, 0x1.f915dap+1f, 589, 52, 0x1p-118f});
#if CATENAE_CUTS_KIND == 1
    constexpr design k_highpass_at_0_05 =
        design::from_table({{{0x1.b9febp-1f, -0x1.b9febp-1f, 0.0f, -0x1.73fd62p-1f, 0.0f},
                             {0x1.b0a046p-1f, -0x1.b0a046p+0f, 0x1.b0a046p-1f, -0x1.a5c5fcp+0f, 0x1.76f52p-1f}}},
                           {0x1.445f1p-3f, 0x1.fe2a4ap+2f, 1145, 103, 0x1.3079ecp-118f});
#endif
#else
    using value_type = std::int32_t;
    using design     = catenae::biquad_design<catenae::q31, 2>;

    constexpr design k_highpass_at_0_1 = design::from_table(
        {{{810420305, -810420305, 0, -547098786, 0}, {750609891, -1501219783, 750609892, -1342731793, 585965948}}},
        {0x1.4cb7cp-2f, 0x1.f915d8p+1f, 151, 52, 0.0f});
#if CATENAE_CUTS_KIND == 3
    constexpr design k_highpass_at_0_05 = design::from_table(
        {{{926930462, -926930462, 0, -780119099, 0}, {907282618, -1814565235, 907282617, -1769045721, 786342925}}},
        {0x1.445f1p-3f, 0x1.fe2a52p+2f, 288, 103, 0.0f});
#endif
#endif

#if CATENAE_CUTS_KIND == 0
    constexpr auto k_path = catenae::chain(catenae::butterworth<float, 2, 3>{k_highpass_at_0_1});
#elif CATENAE_CUTS_KIND == 1
    using ramped_type     = catenae::ramped_butterworth<float, 2, 3>;
    constexpr auto k_path = catenae::chain(ramped_type{k_highpass_at_0_1, 64});
#elif CATENAE_CUTS_KIND == 2
    constexpr auto k_path = catenae::chain(catenae::butterworth<catenae::q31, 2, 3>{k_highpass_at_0_1});
#elif CATENAE_CUTS_KIND == 3
    using ramped_type     = catenae::ramped_butterworth<catenae::q31, 2, 3>;
    constexpr auto k_path = catenae::chain(ramped_type{k_highpass_at_0_1, 64});
#else
#error "CATENAE_CUTS_KIND: 0 to 3, as the list above names them"
#endif

    CATENAE_CONSTINIT catenae::memory_of<decltype(k_path)> s_memory{};

} // namespace


// The counted region: callgrind's --toggle-collect names it on the host.
extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    std::array<value_type, 64 * 2> in{};
    std::array<value_type, 64 * 2> out{};
    std::uint64_t                  hash = k_fnv_basis;
    std::uint32_t                  seed = 1;
#if CATENAE_CUTS_KIND % 2 == 1
    auto path = k_path; // a copy, whose filter each buffer sets
#endif
    for (int block = 0; block < k_blocks; ++block) {
        for (value_type& v : in) {
            seed = seed * 1664525u + 1013904223u;
#if CATENAE_CUTS_KIND <= 1
            v = static_cast<float>(seed / 256u) / 16777216.0f - 0.5f;
#else
            v = static_cast<std::int32_t>(seed) / 2; // half scale
#endif
        }
#if CATENAE_CUTS_KIND % 2 == 1
        auto& filter = path.stage<ramped_type>();
        filter.set_design(filter.design().with_filter(block % 2 == 0 ? k_highpass_at_0_05 : k_highpass_at_0_1));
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
