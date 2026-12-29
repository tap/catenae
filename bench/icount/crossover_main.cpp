/// @file crossover_main.cpp
/// @brief The crossover in the ratchet: the static form, and the moving one at rest and ramping, at
/// two, four and five bands of order 4 and three of order 8, and the band sum behind one, in float.
//
// Copyright 2026 Timothy Place
//
// One scenario per binary, chosen at compile time (bare-metal targets have no argv). Each runs 1000
// buffers of 64 frames of float noise through crossover<float, Ch, Bands, Order, Redesign> as a
// chain of one, and folds the first and the last value written each buffer into a checksum:
//
//   catenae_icount_crossover_steps_lr<O>_<B>_f32   CATENAE_CROSSOVER_KIND=0: the static form,
//                                                  redesign::steps, of B bands of order O, stereo
//   catenae_icount_crossover_rest_lr<O>_<B>_f32    1: the moving form of the same design, which
//                                                  never changes: the static row's checksum with
//                                                  contraction off, which is what is promised
//   catenae_icount_crossover_ramp_lr<O>_<B>_f32    2: a new design before every buffer, a third of
//                                                  an octave up and back, over a ramp of the
//                                                  buffer's 64 frames, so 63 of them ramp and the
//                                                  last is at rest
//   ..._mono_f32                                   CATENAE_CROSSOVER_CH=1: the same, one channel
//   catenae_icount_crossover_sum_lr4_4_f32         CATENAE_CROSSOVER_SUM=1: the static form of four
//                                                  bands of order 4 with a band_sum behind it
//
// The crossovers are evenly spaced in the logarithm from 100 Hz to 8 kHz at 48 kHz, and two bands
// cross at 1 kHz. Each design is a constant, its `g` by svf_fit_g, so no row calls a designer or the
// maths library; the numbers beside them are round ones, and nothing here reads them. A buffer's
// noise is made out of line, so that every row of one channel count runs the same code for it and
// two rows' difference is the crossover's own.

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "call_marker.h"
#include "catenae/catenae.h"
#include "catenae/compiler.h"

#ifndef CATENAE_CROSSOVER_KIND
#define CATENAE_CROSSOVER_KIND 0
#endif
#ifndef CATENAE_CROSSOVER_BANDS
#define CATENAE_CROSSOVER_BANDS 4
#endif
#ifndef CATENAE_CROSSOVER_ORDER
#define CATENAE_CROSSOVER_ORDER 4
#endif
#ifndef CATENAE_CROSSOVER_CH
#define CATENAE_CROSSOVER_CH 2
#endif
#ifndef CATENAE_CROSSOVER_SUM
#define CATENAE_CROSSOVER_SUM 0
#endif

extern "C" std::uint64_t catenae_host_counted() noexcept;


namespace {

    constexpr int           k_buffers   = 1000;
    constexpr std::size_t   k_frames    = 64;
    constexpr std::size_t   k_channels  = CATENAE_CROSSOVER_CH;
    constexpr std::size_t   k_bands     = CATENAE_CROSSOVER_BANDS;
    constexpr std::size_t   k_order     = CATENAE_CROSSOVER_ORDER;
    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;

#if CATENAE_CROSSOVER_BANDS == 2
    constexpr std::array<double, 1> k_hertz = {1000.0};
#elif CATENAE_CROSSOVER_BANDS == 3
    constexpr std::array<double, 2> k_hertz = {100.0, 8000.0};
#elif CATENAE_CROSSOVER_BANDS == 4
    constexpr std::array<double, 3> k_hertz = {100.0, 894.4271909999159, 8000.0};
#elif CATENAE_CROSSOVER_BANDS == 5
    constexpr std::array<double, 4> k_hertz = {100.0, 430.8869380063767, 1856.635533445111, 8000.0};
#else
#error "CATENAE_CROSSOVER_BANDS: 2 to 5"
#endif

    using filter = catenae::crossover_design<float, k_bands, k_order>;

    /// The design whose crossovers are `k_hertz` times `up`.
    constexpr filter filter_at(double up) noexcept {
        filter::gs_type g{};
        for (std::size_t s = 0; s < g.size(); ++s) {
            const auto frequency = static_cast<float>(k_hertz[s] * up / 48000.0);
            g[s]                 = catenae::svf_fit_g(2.0f * frequency); // of a fraction of Nyquist
        }
        return filter::from_table(g, {8.0f, 8.0f, 1600, 210, 1.0e-33f});
    }

    constexpr filter k_filter = filter_at(1.0);

#if CATENAE_CROSSOVER_KIND == 0
    using stage = catenae::crossover<float, k_channels, k_bands, k_order, catenae::redesign::steps>;
    constexpr stage k_stage{k_filter};
#elif CATENAE_CROSSOVER_KIND == 1 || CATENAE_CROSSOVER_KIND == 2
    using stage = catenae::crossover<float, k_channels, k_bands, k_order, catenae::redesign::ramps>;
    constexpr stage k_stage{k_filter, std::uint32_t{k_frames}};
#else
#error "CATENAE_CROSSOVER_KIND: 0, 1 or 2"
#endif

#if CATENAE_CROSSOVER_KIND == 2
    constexpr stage::design_type k_third_up{filter_at(1.2599210498948732), std::uint32_t{k_frames}};
#endif

#if CATENAE_CROSSOVER_SUM
    auto s_path = k_stage | catenae::band_sum<float, k_channels, k_bands>{};
#else
    auto s_path = catenae::chain(k_stage);
#endif
    using path_t = decltype(s_path);

    CATENAE_CONSTINIT catenae::memory_of<path_t> s_memory{};
    CATENAE_CONSTINIT std::array<float, k_frames * path_t::input_port::values_per_frame> s_in{};
    CATENAE_CONSTINIT std::array<float, k_frames * path_t::output_port::values_per_frame> s_out{};


    /// The next buffer's input, on [-0.5, 0.5).
    CATENAE_PROBE_NOINLINE void fill(std::uint32_t& seed) noexcept {
        std::uint32_t at = seed;
        for (float& v : s_in) {
            at = at * 1664525u + 1013904223u;
            v  = static_cast<float>(at / 256u) / 16777216.0f - 0.5f;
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
#if CATENAE_CROSSOVER_KIND == 2
        catenae::apply_design<0>(s_path, buffer % 2 == 0 ? k_third_up : k_stage.design());
#endif
        s_path.process(s_memory, s_in, s_out);
        for (const std::size_t at : {std::size_t{0}, s_out.size() - 1}) {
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
