/// @file filter_bank_main.cpp
/// @brief The filter bank in the ratchet: the static form, the moving one at rest and ramping, and the
/// band meter over the static one's bands, at ten octave and 31 third-octave bands, one section a band
/// and three, in float.
//
// Copyright 2026 Timothy Place
//
// One scenario per binary, chosen at compile time (bare-metal targets have no argv). Each runs 1000
// buffers of 64 frames of float noise, one channel, through
// filter_bank<float, 1, Bands, Sections, Redesign> as a chain of one, and folds the first and the last
// value written each buffer into a checksum:
//
//   catenae_icount_filter_bank_steps_<B>_<K>_f32   CATENAE_FILTER_BANK_KIND=0: the static form,
//                                                  redesign::steps, of B bands of K sections
//   catenae_icount_filter_bank_rest_<B>_<K>_f32    1: the moving form of the same design, which never
//                                                  changes: the static row's checksum with
//                                                  contraction off, which is what is promised
//   catenae_icount_filter_bank_ramp_<B>_<K>_f32    2: a new design before every buffer, a third of an
//                                                  octave down and back, over a ramp of the buffer's
//                                                  64 frames, so 63 of them ramp and the last is at
//                                                  rest
//   catenae_icount_band_meter_<B>_<K>_f32          3: band_meter<float, 1, B, K> of the static row's
//                                                  design in a tap, a result every 480 frames with the
//                                                  time weighting F at 48 kHz; its checksum folds the
//                                                  latest result's first and last level too
//
// The bands are read by their centres, ten octaves from 31.6 Hz to 15.8 kHz or 31 third-octaves from
// 20 Hz to 20 kHz at 48 kHz: every band then has the same damping, and its corners the same ratios to
// its centre, which are the numbers below, from the band-pass transform in double. So a design is a
// constant, its `g` by svf_fit_g, and no row calls a designer or the maths library; the numbers beside
// the words are round ones, and nothing here reads them. A buffer's noise is made out of line, so that
// every row runs the same code for it and two rows' difference is the bank's own, or the meter's.

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "call_marker.h"
#include "catenae/catenae.h"
#include "catenae/compiler.h"

#ifndef CATENAE_FILTER_BANK_KIND
#define CATENAE_FILTER_BANK_KIND 0
#endif
#ifndef CATENAE_FILTER_BANK_BANDS
#define CATENAE_FILTER_BANK_BANDS 10
#endif
#ifndef CATENAE_FILTER_BANK_SECTIONS
#define CATENAE_FILTER_BANK_SECTIONS 1
#endif

extern "C" std::uint64_t catenae_host_counted() noexcept;


namespace {

    constexpr int           k_buffers   = 1000;
    constexpr std::size_t   k_frames    = 64;
    constexpr std::size_t   k_bands     = CATENAE_FILTER_BANK_BANDS;
    constexpr std::size_t   k_sections  = CATENAE_FILTER_BANK_SECTIONS;
    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;

    using table  = catenae::filter_bank_table<float, k_bands, k_sections>;
    using filter = catenae::filter_bank_design<float, k_bands, k_sections>;

    /// What a section is to its band: its corner over the band's centre, its damping and its scale.
    struct part {
        double corner;
        double k;
        double m1;
    };

#if CATENAE_FILTER_BANK_BANDS == 10
    constexpr double k_lowest = 31.622776601683793; ///< the lowest centre
    constexpr double k_step   = 1.9952623149688795; ///< from a centre to the next, 10^0.3
#if CATENAE_FILTER_BANK_SECTIONS == 1
    constexpr std::array<part, 1> k_parts = {{{1.0, 0.7045917602386165, 0.7045917602386165}}};
#else
    constexpr std::array<part, 3> k_parts = {{{1.0, 0.7045917602386165, 0.7045917602386165},
                                              {0.7372925167768748, 0.3365445363360848, 0.9556475133082701},
                                              {1.3563137794637725, 0.3365445363360848, 0.5194902322065779}}};
#endif
#elif CATENAE_FILTER_BANK_BANDS == 31
    constexpr double k_lowest = 19.952623149688797; ///< the lowest centre
    constexpr double k_step   = 1.2589254117941673; ///< from a centre to the next, 10^0.1
#if CATENAE_FILTER_BANK_SECTIONS == 1
    constexpr std::array<part, 1> k_parts = {{{1.0, 0.23076751616821778, 0.23076751616821778}}};
#else
    constexpr std::array<part, 3> k_parts = {{{1.0, 0.23076751616821778, 0.23076751616821778},
                                              {0.9049062354817268, 0.11481010331043207, 0.25501815228996483},
                                              {1.1050868706498085, 0.11481010331043205, 0.20882296432725045}}};
#endif
#else
#error "CATENAE_FILTER_BANK_BANDS: 10 or 31"
#endif
    static_assert(k_parts.size() == k_sections, "CATENAE_FILTER_BANK_SECTIONS: 1 or 3");

    /// The words of the bank whose centres are the list's times `down`.
    constexpr table table_at(double down) noexcept {
        table  words{};
        double centre = k_lowest * down;
        for (std::size_t b = 0; b < k_bands; ++b) {
            for (std::size_t s = 0; s < k_sections; ++s) {
                const part& p = k_parts[s];
                const float g = catenae::svf_fit_g(static_cast<float>(2.0 * p.corner * centre / 48000.0));
                const auto  k = static_cast<float>(p.k);
                const float a = 1.0f / (1.0f + g * (g + k));

                words.sections[b * k_sections + s] = {g, k, static_cast<float>(p.m1), a, g * a};
            }
            centre *= k_step;
        }
        words.numbers = {1600.0f, 1600.0f, 500000, 50000, 1.0e-33f};
        return words;
    }

    constexpr table  k_table  = table_at(1.0);
    constexpr filter k_filter = filter::from_table(k_table.sections, k_table.numbers);

#if CATENAE_FILTER_BANK_KIND == 0
    using stage = catenae::filter_bank<float, 1, k_bands, k_sections, catenae::redesign::steps>;
    constexpr stage k_stage{k_filter};
#elif CATENAE_FILTER_BANK_KIND == 1 || CATENAE_FILTER_BANK_KIND == 2
    using stage = catenae::filter_bank<float, 1, k_bands, k_sections, catenae::redesign::ramps>;
    constexpr stage k_stage{k_filter, std::uint32_t{k_frames}};
#elif CATENAE_FILTER_BANK_KIND == 3
    using meter = catenae::band_meter<float, 1, k_bands, k_sections>;
    using stage = catenae::tap<1, meter>;

    /// `1 - exp(-1 / 6000)` by its series.
    constexpr float k_fast = (1.0f / 6000.0f) * (1.0f - 1.0f / 12000.0f);
    constexpr stage k_stage{meter{meter::design_type::from_table(k_filter, k_fast)}};
#else
#error "CATENAE_FILTER_BANK_KIND: 0, 1, 2 or 3"
#endif

    /// The values the chain writes a frame: a band each, or the meter's one channel passed on.
    constexpr std::size_t k_written = stage::output_port::channels;

#if CATENAE_FILTER_BANK_KIND == 2
    constexpr table              k_table_down = table_at(0.7943282347242815); // 10^-0.1
    constexpr stage::design_type k_third_down{filter::from_table(k_table_down.sections, k_table_down.numbers),
                                              std::uint32_t{k_frames}};
#endif

    auto s_path  = catenae::chain(k_stage);
    using path_t = decltype(s_path);

    CATENAE_CONSTINIT catenae::memory_of<path_t> s_memory{};
    CATENAE_CONSTINIT std::array<float, k_frames> s_in{};
    CATENAE_CONSTINIT std::array<float, k_frames * k_written> s_out{};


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
#if CATENAE_FILTER_BANK_KIND == 2
        catenae::apply_design<0>(s_path, buffer % 2 == 0 ? k_third_down : k_stage.design());
#endif
        s_path.process(s_memory, s_in, s_out);
        for (const std::size_t at : {std::size_t{0}, s_out.size() - 1}) {
            std::uint32_t bits = 0;
            std::memcpy(&bits, &s_out[at], sizeof bits);
            hash ^= bits;
            hash *= k_fnv_prime;
        }
#if CATENAE_FILTER_BANK_KIND == 3
        const meter::result_type& levels = catenae::stage<0>(s_path).result(path_t::stage_state<0>(s_memory.state));
        for (const float level : {levels.front(), levels.back()}) {
            std::uint32_t bits = 0;
            std::memcpy(&bits, &level, sizeof bits);
            hash ^= bits;
            hash *= k_fnv_prime;
        }
#endif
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
