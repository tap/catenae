/// @file svf_main.cpp
/// @brief The state-variable filter in the ratchet: svf<S, 2, Sections> at one to four
/// sections, steady and ramping, in float, q15, q31 and Q4.27, beside the recursive family's
/// biquads (recursive_main.cpp).
//
// Copyright 2026 Timothy Place
//
// One scenario per binary, chosen at compile time (bare-metal targets have no argv):
//
//   catenae_icount_svf_<N>        CATENAE_SVF_SECTIONS=N, CATENAE_SVF_RAMP=0: 1000 buffers of 64
//                                 stereo frames through a Butterworth low-pass at 0.1 of N
//                                 sections, its design never changing
//   catenae_icount_svf_ramp_<N>   CATENAE_SVF_RAMP=1: the same, the design set to the low-pass at
//                                 0.05 and at 0.1 by turns before each buffer, over a ramp of 128
//                                 frames, so every frame ramps
//   catenae_icount_svf_<T>_<N>, catenae_icount_svf_ramp_<T>_<N>
//                                 CATENAE_SVF_T=q15, q31 or q4_27: the same in that format, its
//                                 input half its full scale
//   catenae_icount_svf_jump_q31_<N>
//                                 CATENAE_SVF_RAMP=2: the ramp in q31 toward the low-pass at 0.02
//                                 and at 0.2 by turns, each redirected half way, so that g runs,
//                                 after the first buffers, between 0.284 and 0.505 and moves by
//                                 0.0035 a frame. A section's divisor then moves by more than 2^-8
//                                 of itself a frame where its k is above 1, and its a1 is a
//                                 quotient and one Newton step where the ramp's are two steps from
//                                 the frame before's; where its k is below 1 it takes the two
//                                 steps. So the quotient is every section's at one, the first's of
//                                 two (the second's k is 0.77) and the first three's of four (the
//                                 fourth's is 0.39)
//   catenae_icount_svf_idle_f32, catenae_icount_svf_idle_q31
//                                 CATENAE_SVF_SECTIONS=3, CATENAE_SVF_IDLE=1: the steady filter of
//                                 order 4 in a type of three sections, by its spec's order, so the
//                                 third passes its input: in float the output of catenae_icount_svf_2
//                                 at the run of three sections
//
// The rows are from_spec()'s at those corners in float, and the words of q31's from_spec(), which are any
// fixed format's; the numbers beside them are from_spec()'s too, and nothing here reads them. Each
// prints a checksum of the samples written.

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <type_traits>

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
#ifndef CATENAE_SVF_IDLE
#define CATENAE_SVF_IDLE 0
#endif
#ifndef CATENAE_SVF_T
#define CATENAE_SVF_T float
#endif
#ifndef CATENAE_SVF_FIXED
#define CATENAE_SVF_FIXED 0 // 1 where CATENAE_SVF_T names a fixed-point format
#endif

extern "C" std::uint64_t catenae_host_counted() noexcept;


namespace {

    constexpr int           k_blocks    = 1000;
    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;
    constexpr std::uint32_t k_ramp      = 128;

    using sample     = CATENAE_SVF_T;
    using value_type = catenae::storage_t<sample>;
    using design     = catenae::svf_design<sample, CATENAE_SVF_SECTIONS>;

#if CATENAE_SVF_RAMP == 2
    static_assert(catenae::format_traits<sample>::is_fixed_point, "a jump is a fixed-point ramp's");
#endif
    static_assert(!CATENAE_SVF_IDLE || (CATENAE_SVF_SECTIONS == 3 && !CATENAE_SVF_RAMP),
                  "CATENAE_SVF_IDLE: three sections, steady");
    static_assert((CATENAE_SVF_FIXED != 0) == catenae::format_traits<sample>::is_fixed_point,
                  "CATENAE_SVF_FIXED: 1 where CATENAE_SVF_T is a fixed-point format");

    // The low-pass at 0.1 of the rate and at 0.05; the steady scenarios read the first alone.
    // A jump's are at 0.2 and 0.02.
#if !CATENAE_SVF_FIXED
#if CATENAE_SVF_IDLE
    constexpr design k_at_0_1 = design::from_table({{{0.324919701f, 1.84775901f, 0.0f, 0.0f, 1.0f},
                                                     {0.324919701f, 0.765366852f, 0.0f, 0.0f, 1.0f},
                                                     {0.324919701f, 2.0f, 1.0f, 0.0f, 0.0f}}},
                                                   {4.02118683f, 2.50654507f, 769, 79, 1.83516666e-35f}, k_ramp);
#elif CATENAE_SVF_SECTIONS == 1
    constexpr design                  k_at_0_1 = design::from_table({{{0.324919701f, 1.41421354f, 0.0f, 0.0f, 1.0f}}},
                                                                    {2.17625093f, 0.573101759f, 394, 37, 2.09049337e-36f}, k_ramp);
    [[maybe_unused]] constexpr design k_at_0_05 =
        design::from_table({{{0.158384442f, 1.41421354f, 0.0f, 0.0f, 1.0f}}},
                           {4.46449614f, 0.981288433f, 780, 70, 3.09076595e-36f}, k_ramp);
#elif CATENAE_SVF_SECTIONS == 2
    constexpr design k_at_0_1 = design::from_table(
        {{{0.324919701f, 1.84775901f, 0.0f, 0.0f, 1.0f}, {0.324919701f, 0.765366852f, 0.0f, 0.0f, 1.0f}}},
        {4.02118683f, 2.50654507f, 769, 79, 1.83516666e-35f}, k_ramp);
    [[maybe_unused]] constexpr design k_at_0_05 = design::from_table(
        {{{0.158384442f, 1.84775901f, 0.0f, 0.0f, 1.0f}, {0.158384442f, 0.765366852f, 0.0f, 0.0f, 1.0f}}},
        {8.24931431f, 4.33066654f, 1474, 147, 2.50035942e-35f}, k_ramp);
#elif CATENAE_SVF_SECTIONS == 3
    constexpr design                  k_at_0_1 = design::from_table({{{0.324919701f, 1.93185163f, 0.0f, 0.0f, 1.0f},
                                                                      {0.324919701f, 1.41421354f, 0.0f, 0.0f, 1.0f},
                                                                      {0.324919701f, 0.517638087f, 0.0f, 0.0f, 1.0f}}},
                                                                    {5.94562817f, 4.95820713f, 1166, 134, 9.51393011e-35f}, k_ramp);
    [[maybe_unused]] constexpr design k_at_0_05 =
        design::from_table({{{0.158384442f, 1.93185163f, 0.0f, 0.0f, 1.0f},
                             {0.158384442f, 1.41421354f, 0.0f, 0.0f, 1.0f},
                             {0.158384442f, 0.517638087f, 0.0f, 0.0f, 1.0f}}},
                           {12.1972294f, 8.72979546f, 2218, 251, 1.5181381e-34f}, k_ramp);
#elif CATENAE_SVF_SECTIONS == 4
    constexpr design                  k_at_0_1 = design::from_table({{{0.324919701f, 1.9615705f, 0.0f, 0.0f, 1.0f},
                                                                      {0.324919701f, 1.66293919f, 0.0f, 0.0f, 1.0f},
                                                                      {0.324919701f, 1.11114049f, 0.0f, 0.0f, 1.0f},
                                                                      {0.324919701f, 0.390180618f, 0.0f, 0.0f, 1.0f}}},
                                                                    {7.88784266f, 7.81880236f, 1579, 205, 5.34408844e-34f}, k_ramp);
    [[maybe_unused]] constexpr design k_at_0_05 =
        design::from_table({{{0.158384442f, 1.9615705f, 0.0f, 0.0f, 1.0f},
                             {0.158384442f, 1.66293919f, 0.0f, 0.0f, 1.0f},
                             {0.158384442f, 1.11114049f, 0.0f, 0.0f, 1.0f},
                             {0.158384442f, 0.390180618f, 0.0f, 0.0f, 1.0f}}},
                           {16.1816101f, 13.8569107f, 2999, 386, 7.77903315e-34f}, k_ramp);
#else
#error "CATENAE_SVF_SECTIONS: 1 to 4"
#endif
#else
    /// A Butterworth low-pass's words at the corner whose `g` word is given, its Q's `k` words.
    constexpr design::table_type lowpass(std::int32_t g) noexcept {
#if CATENAE_SVF_IDLE
        return {{{g, 124001008, 0, 0, 67108864}, {g, 51362900, 0, 0, 67108864}, {g, 134217728, 67108864, 0, 0}}};
#elif CATENAE_SVF_SECTIONS == 1
        return {{{g, 94906264, 0, 0, 67108864}}};
#elif CATENAE_SVF_SECTIONS == 2
        return {{{g, 124001008, 0, 0, 67108864}, {g, 51362900, 0, 0, 67108864}}};
#elif CATENAE_SVF_SECTIONS == 3
        return {{{g, 129644368, 0, 0, 67108864}, {g, 94906264, 0, 0, 67108864}, {g, 34738104, 0, 0, 67108864}}};
#elif CATENAE_SVF_SECTIONS == 4
        return {{{g, 131638768, 0, 0, 67108864},
                 {g, 111597960, 0, 0, 67108864},
                 {g, 74567376, 0, 0, 67108864},
                 {g, 26184578, 0, 0, 67108864}}};
#else
#error "CATENAE_SVF_SECTIONS: 1 to 4"
#endif
    }

    // from_spec()'s numbers in q31 at one section, which nothing here reads.
#if CATENAE_SVF_RAMP == 2
    constexpr design k_at_0_1 = design::from_table(lowpass(48757448), {0.97f, 0.55f, 55, 21, 0.0f}, k_ramp);
    [[maybe_unused]] constexpr design k_at_0_05 =
        design::from_table(lowpass(4222132), {11.2f, 2.35f, 462, 172, 0.0f}, k_ramp);
#else
    constexpr design k_at_0_1 = design::from_table(lowpass(21804992), {2.18f, 0.57f, 98, 37, 0.0f}, k_ramp);
    [[maybe_unused]] constexpr design k_at_0_05 =
        design::from_table(lowpass(10629000), {4.46f, 0.98f, 190, 70, 0.0f}, k_ramp);
#endif
#endif

    auto s_path  = catenae::chain(catenae::svf<sample, 2, CATENAE_SVF_SECTIONS>{k_at_0_1});
    using path_t = decltype(s_path);

    CATENAE_CONSTINIT catenae::memory_of<path_t> s_memory{};

    /// A sample half its format's full scale at most, from the generator's word: a template, so
    /// that only its own format's branch is compiled.
    template <typename V>
    V input_of(std::uint32_t seed) noexcept {
        if constexpr (std::is_same<V, float>::value) {
            return static_cast<float>(seed / 256u) / 16777216.0f - 0.5f;
        }
        else if constexpr (std::is_same<V, std::int16_t>::value) {
            return static_cast<std::int16_t>(static_cast<std::int32_t>(seed / 131072u) - 16384);
        }
        else {
            return static_cast<std::int32_t>(static_cast<std::int64_t>(seed / 2u) - 1073741824);
        }
    }

} // namespace


// The counted region: callgrind's --toggle-collect names it on the host.
extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    std::array<value_type, 64 * 2> in{};
    std::array<value_type, 64 * 2> out{};
    std::uint64_t                  hash = k_fnv_basis;
    std::uint32_t                  seed = 1;
    for (int block = 0; block < k_blocks; ++block) {
        for (value_type& v : in) {
            seed = seed * 1664525u + 1013904223u;
            v    = input_of<value_type>(seed);
        }
#if CATENAE_SVF_RAMP
        catenae::apply_design<0>(s_path, block % 2 == 0 ? k_at_0_05 : k_at_0_1);
#endif
        s_path.process(s_memory, in, out);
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
    s_path.reset(s_memory.state);
    const std::uint64_t hash = catenae_host_counted();
    const auto          high = static_cast<std::uint32_t>(hash / 4294967296ull);
    const auto          low  = static_cast<std::uint32_t>(hash % 4294967296ull);
    std::printf("CATENAE_ICOUNT_DONE ok=1 checksum=%08" PRIx32 "%08" PRIx32 "\n", high, low);
    return 0;
}
