/// @file agc_main.cpp
/// @brief The leveler in the ratchet: agc<float, 2> unweighted and K-weighted, at the levels and
/// times of examples/leveling_tables.h's programme, agc<q31, 1> at its microphone's, and a stereo
/// leveler keyed by a mono key at the microphone's, in float and q31 (guide: Leveling).
//
// Copyright 2026 Timothy Place
//
// One scenario per binary, chosen at compile time (bare-metal targets have no argv):
//
//   catenae_icount_agc_f32     CATENAE_AGC_KIND=0: agc<float, 2>, no weighting, the programme's design
//   catenae_icount_agc_k_f32   1: the programme's leveler, K-weighted (examples/leveling.h)
//   catenae_icount_agc_q31     2: agc<q31, 1>, no weighting, the microphone's design in fixed point
//   catenae_icount_agc_key1_f32 3: agc<float, 2, detect::key<1>>, the microphone's design
//   catenae_icount_agc_key1_q31 4: agc<q31, 2, detect::key<1>>, the microphone's design in fixed point
//
// Each runs 1000 callbacks of 64 frames (stereo, mono in agc_q31) of noise whose level steps
// every 8 callbacks between -70, -30, -12 and +6 dBFS, as the dynamics family's do
// (dynamics_main.cpp), so the gain holds under the gate and moves above it, and folds the first
// and last value written each call into a checksum. In q31 the noise is integers and its levels
// are -72, -30, -12 and 0 dBFS (a shift of 12, 5 and 2 bits, and full scale), so the counted
// region holds no floating arithmetic. A keyed leveler's key is each frame's sample of the greater
// magnitude, made in the counted region from the input.

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <type_traits>

#include "call_marker.h"
#include "catenae/compiler.h"
#include "leveling.h"

#ifndef CATENAE_AGC_KIND
#define CATENAE_AGC_KIND 0
#endif

extern "C" std::uint64_t catenae_host_counted() noexcept;


namespace {

    constexpr int           k_blocks    = 1000;
    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;

#if CATENAE_AGC_KIND == 0
    constexpr auto k_path = catenae::chain(catenae::agc<float, 2>{example::programme_design});
#elif CATENAE_AGC_KIND == 1
    constexpr auto k_path = catenae::chain(
        example::programme_agc_t{example::programme_design, catenae::biquad<float, 2, 2>{example::k_weighting_48k}});
#elif CATENAE_AGC_KIND == 2
    constexpr auto k_path = catenae::chain(catenae::agc<catenae::q31, 1>{
        catenae::agc_design<catenae::q31, 1>::from_table(example::microphone_numbers_q4_27)});
#elif CATENAE_AGC_KIND == 3
    using keyed_t         = catenae::agc<float, 2, catenae::detect::key<1>>;
    constexpr auto k_path = catenae::chain(keyed_t{example::microphone_design});
#elif CATENAE_AGC_KIND == 4
    using keyed_t = catenae::agc<catenae::q31, 2, catenae::detect::key<1>>;
    constexpr auto k_path =
        catenae::chain(keyed_t{catenae::agc_design<catenae::q31, 1>::from_table(example::microphone_numbers_q4_27)});
#else
#error "CATENAE_AGC_KIND: 0 unweighted, 1 K-weighted, 2 unweighted in q31, 3 keyed or 4 keyed in q31"
#endif
    constexpr bool        k_q31      = CATENAE_AGC_KIND == 2 || CATENAE_AGC_KIND == 4;
    constexpr std::size_t k_channels = CATENAE_AGC_KIND == 2 ? 1 : 2;
    using value_type                 = std::conditional_t<k_q31, std::int32_t, float>;
    using path_t                     = decltype(k_path);

    CATENAE_CONSTINIT catenae::memory_of<path_t> s_memory{};

    /// The levels the input steps through, as amplitudes: -70, -30, -12 and +6 dBFS.
    constexpr std::array<float, 4> k_levels = {3.1622777e-4f, 3.1622777e-2f, 0.25118864f, 1.9952623f};

    /// In q31, as divisors of full-scale noise: -72, -30, -12 and 0 dBFS.
    constexpr std::array<std::int32_t, 4> k_divisors = {4096, 32, 4, 1};

    /// The level of buffer `block`: an amplitude in float, a divisor in q31. Templates, so the branch
    /// of the other format is discarded and never converts.
    template <typename T>
    auto level_at(int block) noexcept {
        if constexpr (std::is_same_v<T, std::int32_t>) {
            return k_divisors[static_cast<std::size_t>(block / 8) % k_divisors.size()];
        }
        else {
            return k_levels[static_cast<std::size_t>(block / 8) % k_levels.size()];
        }
    }

    /// The noise sample of `seed` at `level`.
    template <typename T, typename L>
    T noise(std::uint32_t seed, L level) noexcept {
        if constexpr (std::is_same_v<T, std::int32_t>) {
            return static_cast<std::int32_t>(seed) / level;
        }
        else {
            return level * (static_cast<float>(seed >> 8) / 8388608.0f - 1.0f);
        }
    }

#if CATENAE_AGC_KIND >= 3
    /// The magnitude of `v`, widened, so that the most negative word has one.
    template <typename T>
    auto magnitude(T v) noexcept {
        if constexpr (std::is_integral_v<T>) {
            const auto w = static_cast<std::int64_t>(v);
            return w < 0 ? -w : w;
        }
        else {
            return v < 0.0f ? -v : v;
        }
    }
#endif

} // namespace


// The counted region: callgrind's --toggle-collect names it on the host.
extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    std::array<value_type, 64 * k_channels> in{};
    std::array<value_type, 64 * k_channels> out{};
    std::uint64_t                           hash = k_fnv_basis;
    std::uint32_t                           seed = 1;
    k_path.reset(s_memory.state);
    for (int block = 0; block < k_blocks; ++block) {
        const auto level = level_at<value_type>(block);
        for (value_type& v : in) {
            seed = seed * 1664525u + 1013904223u;
            v    = noise<value_type>(seed, level);
        }
#if CATENAE_AGC_KIND >= 3
        std::array<value_type, 64> key{};
        for (std::size_t f = 0; f < key.size(); ++f) {
            const value_type l = in[2 * f];
            const value_type r = in[2 * f + 1];
            key[f]             = magnitude(r) > magnitude(l) ? r : l;
        }
        k_path.process(s_memory, in, out, catenae::key<keyed_t>(key));
#else
        k_path.process(s_memory, in, out);
#endif
        for (const std::size_t at : {std::size_t{0}, out.size() - 1}) {
            std::uint32_t bits = 0;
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
