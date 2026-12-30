/// @file multiband_main.cpp
/// @brief The holder of bands in the ratchet: `each_band` of four and of eight stereo gains, and a
/// `multiband` of three and of five stereo bands of gains behind a static crossover, in float; and
/// the multiband of three in Q4.27 between two converts from and to q31.
//
// Copyright 2026 Timothy Place
//
// One scenario per binary, chosen at compile time (bare-metal targets have no argv). Each runs 1000
// buffers of 64 frames of noise through a chain and folds the last frame written each buffer,
// every channel of it, into a checksum:
//
//   catenae_icount_each_band_<B>_f32   CATENAE_MULTIBAND_SPLIT=0: a chain of one each_band of B
//                                      stereo gains, whose input is the 2 B channels of the bands
//   catenae_icount_multiband_<B>_f32   1: multiband_of() of a static crossover of B bands of order 4
//                                      and a stereo gain in each, its input and output stereo
//   catenae_icount_multiband_3_q4_27   CATENAE_MULTIBAND_Q4_27=1: a q31 stereo signal converted to
//                                      Q4.27, that multiband of three bands there, and back to q31
//
// Each band's gain has a level of its own, so a band put in another's place moves the checksum, and
// no ramp. The crossovers are those of the crossover's own rows (crossover_main.cpp): evenly spaced in
// the logarithm from 100 Hz to 8 kHz at 48 kHz, their design a constant whose `g` is svf_fit_g's, so no
// row calls a designer or the maths library, and in Q4.27 that `g` rounded to its word; the numbers
// beside it are round ones, and nothing here reads them. A buffer's noise is made out of line, as
// those rows make theirs.

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <type_traits>
#include <utility>

#include "call_marker.h"
#include "catenae/catenae.h"
#include "catenae/compiler.h"

#ifndef CATENAE_MULTIBAND_SPLIT
#define CATENAE_MULTIBAND_SPLIT 0
#endif
#ifndef CATENAE_MULTIBAND_BANDS
#define CATENAE_MULTIBAND_BANDS 4
#endif
#ifndef CATENAE_MULTIBAND_Q4_27
#define CATENAE_MULTIBAND_Q4_27 0
#endif

extern "C" std::uint64_t catenae_host_counted() noexcept;


namespace {

    constexpr int           k_buffers   = 1000;
    constexpr std::size_t   k_frames    = 64;
    constexpr std::size_t   k_bands     = CATENAE_MULTIBAND_BANDS;
    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;

#if CATENAE_MULTIBAND_Q4_27
#if !CATENAE_MULTIBAND_SPLIT
#error "CATENAE_MULTIBAND_Q4_27: the multiband's alone"
#endif
    using sample = catenae::q4_27;
#else
    using sample = float;
#endif

    /// A float as a word of `Point` for 1: itself in float, and the nearest integer in Q4.27. A
    /// template, so that only its own format's branch is compiled.
    template <typename Word, std::int32_t Point>
    constexpr Word word_of(float v) noexcept {
        if constexpr (std::is_same<Word, float>::value) {
            return v;
        }
        else {
            return static_cast<Word>(static_cast<double>(v) * static_cast<double>(Point) + 0.5);
        }
    }

    /// Band b's stage: a stereo gain, its level a half and an eighth more a band.
    constexpr catenae::gain<sample, 2> gain_of(std::size_t b) noexcept {
        using level = catenae::storage_t<sample>;
        return {word_of<level, 134217728>(0.5f + 0.125f * static_cast<float>(b)), 0}; // 2^27 is 1 in Q4.27
    }

#if CATENAE_MULTIBAND_SPLIT

#if CATENAE_MULTIBAND_BANDS == 3
    constexpr std::array<double, 2> k_hertz = {100.0, 8000.0};
#elif CATENAE_MULTIBAND_BANDS == 5
    constexpr std::array<double, 4> k_hertz = {100.0, 430.8869380063767, 1856.635533445111, 8000.0};
#else
#error "CATENAE_MULTIBAND_BANDS: 3 or 5 behind a crossover"
#endif

    using split_t = catenae::crossover<sample, 2, k_bands, 4, catenae::redesign::steps>;

    constexpr split_t split_of_hertz() noexcept {
        using gs_type = split_t::design_type::gs_type;
        gs_type g{};
        for (std::size_t s = 0; s < g.size(); ++s) {
            const auto frequency = static_cast<float>(k_hertz[s] / 48000.0);
            const auto tangent   = catenae::svf_fit_g(2.0f * frequency);            // of a fraction of Nyquist
            g[s]                 = word_of<gs_type::value_type, 67108864>(tangent); // 2^26 is 1 in Q5.26
        }
        return split_t{split_t::design_type::from_table(g, {8.0f, 8.0f, 1600, 210, 1.0e-33f})};
    }

    template <std::size_t... B>
    constexpr auto path_of(std::index_sequence<B...>) noexcept {
#if CATENAE_MULTIBAND_Q4_27
        return catenae::convert<catenae::q31, sample, 2>{} | catenae::multiband_of(split_of_hertz(), gain_of(B)...)
               | catenae::convert<sample, catenae::q31, 2>{};
#else
        return catenae::multiband_of(split_of_hertz(), gain_of(B)...);
#endif
    }

#else

    template <std::size_t... B>
    constexpr auto path_of(std::index_sequence<B...>) noexcept {
        return catenae::chain(catenae::each_band{gain_of(B)...});
    }

#endif

    CATENAE_CONSTINIT auto s_path = path_of(std::make_index_sequence<k_bands>{});
    using path_t                  = decltype(s_path);
    using value_type              = catenae::storage_t<path_t::input_port::format>;

    CATENAE_CONSTINIT catenae::memory_of<path_t> s_memory{};
    CATENAE_CONSTINIT std::array<value_type, k_frames * path_t::input_port::values_per_frame> s_in{};
    CATENAE_CONSTINIT std::array<value_type, k_frames * path_t::output_port::values_per_frame> s_out{};


    /// A sample on [-0.5, 0.5) from the generator's word.
    template <typename V>
    constexpr V input_of(std::uint32_t word) noexcept {
        if constexpr (std::is_same<V, float>::value) {
            return static_cast<float>(word / 256u) / 16777216.0f - 0.5f;
        }
        else {
            return static_cast<V>(word / 2u) - V{1073741824}; // q31's
        }
    }

    /// The next buffer's input.
    CATENAE_PROBE_NOINLINE void fill(std::uint32_t& seed) noexcept {
        std::uint32_t at = seed;
        for (value_type& v : s_in) {
            at = at * 1664525u + 1013904223u;
            v  = input_of<value_type>(at);
        }
        seed = at;
    }

} // namespace


// The counted region: callgrind's --toggle-collect names it on the host.
extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    std::uint64_t hash = k_fnv_basis;
    std::uint32_t seed = 1;
    for (int buffer = 0; buffer < k_buffers; ++buffer) {
        fill(seed);
        s_path.process(s_memory, s_in, s_out);
        for (std::size_t at = s_out.size() - path_t::output_port::values_per_frame; at < s_out.size(); ++at) {
            std::uint32_t bits = 0;
            std::memcpy(&bits, &s_out[at], sizeof bits);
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
