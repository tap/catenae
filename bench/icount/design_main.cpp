/// @file design_main.cpp
/// @brief What one recursive from_spec() costs, in instructions (PLAN.md 3.3: on each design's
/// card): the worst single call over a few frequencies.
//
// Copyright 2026 Timothy Place
//
// One scenario per binary, chosen at compile time (bare-metal targets have no argv), each a
// callmax_ scenario: every from_spec() is bracketed by tools/probe/call_marker.h's markers and the
// count is the worst single call (QEMU keys only, scripts/icount.py):
//
//   catenae_icount_callmax_design_cookbook        CATENAE_DESIGN_SECTIONS=0: each of the
//                                                 cookbook's nine at 0.05 and at 0.2
//   catenae_icount_callmax_design_butterworth_<N> CATENAE_DESIGN_SECTIONS=N/2: the order-N
//                                                 Butterworth at 0.45 / 2, 4, 8 and 16
//   catenae_icount_callmax_design_cut             CATENAE_DESIGN_CUT=8: a high-pass of order 1, 3,
//                                                 5, 7 and 8, each asked by the spec's order of the
//                                                 type of order 8, at 0.45 / 2, 4, 8 and 16
//   catenae_icount_callmax_design_cut_16          CATENAE_DESIGN_CUT=16: the same of order 9, 11, 13,
//                                                 15 and 16, of the type of order 16
//
// In float, or in the format CATENAE_DESIGN_T names: catenae_icount_callmax_design_q31_cookbook,
// catenae_icount_callmax_design_q31_butterworth_<N> and catenae_icount_callmax_design_q31_cut make the same designs in
// q31, their L-infinity scaling, Q2.30 rounding and gain shift included. Each design's rows go through an FNV-1a-64
// fold (a fixed-point design's shift too), so the checksum is a bit-exact fingerprint of what from_spec() returned on
// the target.
//
//   catenae_icount_callmax_design_svf             CATENAE_DESIGN_SVF=1: svf_design<float>'s
//                                                 from_spec() of a low-pass at one section, a peak at
//                                                 two and a low-pass at four, at 0.001, 0.05 and
//                                                 0.2, and a bell and a morph at one
//   catenae_icount_callmax_design_svf_double      the same in double
//   catenae_icount_callmax_design_svf_q31         the same in q31: the float design rounded to the
//                                                 words, its sums counted (svf_design.h)
//   catenae_icount_callmax_design_svf_cut, _q31   CATENAE_DESIGN_SVF=5: a high-pass of order 1, 3, 5 and 7
//                                                 asked of four sections, each at 0.45 / 2, 4, 8 and 16
//   catenae_icount_callmax_design_q31_cut_<H>hz, callmax_design_svf_cut_q31_<H>hz
//                                                 CATENAE_DESIGN_CUT=8 and CATENAE_DESIGN_SVF=5,
//                                                 CATENAE_DESIGN_HERTZ=H: one high-pass of order 8 at
//                                                 H Hz of 48 kHz, where svf's count of its sums
//                                                 grows as the corner falls and biquad's does not
//   catenae_icount_callmax_design_svf_count_<D>   CATENAE_DESIGN_SVF=2, CATENAE_DESIGN_COUNT=0, 1
//                                                 or 2: one q31 from_spec() whose count is the card's
//                                                 example, a low-pass at 0.01 of Q 0.7071
//                                                 (short), at 0.01 of Q 20 (sharp) and at 1e-4 of
//                                                 Q 100 (lowest)
//   catenae_icount_callmax_design_svf_ranged     CATENAE_DESIGN_SVF=3: svf_controlled_design's
//                                                 from_spec() over a range, in float: a low-pass at
//                                                 one section and at four over 0.001 to 0.2, a
//                                                 peak at two, a bell, a morph and a high shelf
//                                                 of +12 dB at one, each resting at 0.05
//   catenae_icount_callmax_design_svf_ranged_double, _q31
//                                                 the same in double and in q31, the q31 count of
//                                                 its sums over the range among it
//   catenae_icount_callmax_design_svf_ranged_count_<D>
//                                                 CATENAE_DESIGN_SVF=4: one q31 from_spec() over a
//                                                 range that reaches up from the point of the
//                                                 count's rows above: 0.01 to 0.4 at Q 0.7071
//                                                 (short) and at Q 20 (sharp), and 1e-4 to 0.01 at
//                                                 Q 100 (lowest)
//   catenae_icount_callmax_design_crossover       CATENAE_DESIGN_CROSSOVER=1: crossover_design's
//                                                 from_spec() of two, four and five bands of order
//                                                 4 and of three of order 8, the lowest crossover
//                                                 at 0.001, 0.05 and 0.2 and each other 4, 2 and
//                                                 1.25 times the one below it
//   catenae_icount_callmax_design_crossover_q4_27 the same in Q4.27, whose designer works in float
//                                                 and derives a1 and a2 in integers
//   catenae_icount_callmax_design_crossover_pole  CATENAE_DESIGN_CROSSOVER=2: four bands of orders
//                                                 2 and 3, whose designer is the one of the orders
//                                                 with a real pole, at the same corners
//   catenae_icount_callmax_design_crossover_lr16  CATENAE_DESIGN_CROSSOVER=3: four bands of order
//                                                 16, the longest path a crossover's rows run
//   catenae_icount_callmax_design_filter_bank     CATENAE_DESIGN_FILTER_BANK=1: filter_bank_design's
//                                                 from_spec() of the standard's ten octave bands and
//                                                 of its 31 third-octaves at 48 kHz, by their edges,
//                                                 each of one section a band and of three, the
//                                                 third-octaves' into a table
//
// A float design's last bits are its target's maths library's, so these judge a design by a
// tolerance (ok=1 when each low-pass's g, and the g of each crossover design's lowest corner, is
// tan(pi f) within 1e-5 of it, and the g of each filter bank's lowest band is the geometric mean of
// its two edges' tangents within 1e-5) and their checksum is compared only between builds of one
// target.

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "call_marker.h"
#include "catenae/bands.h"
#include "catenae/biquad_design.h"
#include "catenae/crossover_design.h"
#include "catenae/filter_bank_design.h"
#include "catenae/svf_controlled_design.h"
#include "catenae/svf_design.h"

#ifndef CATENAE_DESIGN_SVF
#define CATENAE_DESIGN_SVF 0
#endif
#ifndef CATENAE_DESIGN_CROSSOVER
#define CATENAE_DESIGN_CROSSOVER 0
#endif
#ifndef CATENAE_DESIGN_FILTER_BANK
#define CATENAE_DESIGN_FILTER_BANK 0
#endif
#ifndef CATENAE_DESIGN_CUT
#define CATENAE_DESIGN_CUT 0
#endif
#ifndef CATENAE_DESIGN_HERTZ
#define CATENAE_DESIGN_HERTZ 0
#endif
#if CATENAE_DESIGN_HERTZ != 0 && CATENAE_DESIGN_HERTZ != 20 && CATENAE_DESIGN_HERTZ != 100
#error "CATENAE_DESIGN_HERTZ: 20 or 100"
#endif
#if CATENAE_DESIGN_CUT != 0 && CATENAE_DESIGN_CUT != 8 && CATENAE_DESIGN_CUT != 16
#error "CATENAE_DESIGN_CUT: a type of order 8 or 16"
#endif
// An svf scenario reads no sections, nor do the crossover's, the filter bank's and the cut's.
#if !CATENAE_DESIGN_SVF && !CATENAE_DESIGN_CROSSOVER && !CATENAE_DESIGN_FILTER_BANK && !CATENAE_DESIGN_CUT             \
    && !defined(CATENAE_DESIGN_SECTIONS)
#define CATENAE_DESIGN_SECTIONS 0
#endif
#ifndef CATENAE_DESIGN_T
#define CATENAE_DESIGN_T float
#endif

extern "C" std::uint64_t catenae_host_counted() noexcept;


namespace {

    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;

    using design_format = CATENAE_DESIGN_T;

    // Each scenario compiles only the helpers it calls: Clang refuses a template no one uses.
#if CATENAE_DESIGN_CROSSOVER
    /// A crossover design's words and tails, folded.
    template <std::size_t Bands, std::size_t Order>
    std::uint64_t fold(std::uint64_t hash, const catenae::crossover_design<design_format, Bands, Order>& d) noexcept {
        for (const auto& row : d.words()) {
            for (const auto c : row) {
                static_assert(sizeof c == 4, "a word of 32 bits");
                std::uint32_t bits = 0;
                std::memcpy(&bits, &c, sizeof bits);
                hash = (hash ^ bits) * k_fnv_prime;
            }
        }
        hash = (hash ^ d.tail_frames()) * k_fnv_prime;
        return (hash ^ d.practical_tail_frames()) * k_fnv_prime;
    }
#elif CATENAE_DESIGN_FILTER_BANK
    /// A filter bank design's words and tails, folded.
    template <std::size_t Bands, std::size_t Sections>
    std::uint64_t fold(std::uint64_t                                                      hash,
                       const catenae::filter_bank_design<design_format, Bands, Sections>& d) noexcept {
        for (std::size_t i = 0; i < Bands * Sections; ++i) {
            const auto& row = d.data()[i];
            for (const auto c : {row.g, row.k, row.m1, row.a1, row.a2}) {
                static_assert(sizeof c == 4, "a word of 32 bits");
                std::uint32_t bits = 0;
                std::memcpy(&bits, &c, sizeof bits);
                hash = (hash ^ bits) * k_fnv_prime;
            }
        }
        hash = (hash ^ d.tail_frames()) * k_fnv_prime;
        return (hash ^ d.practical_tail_frames()) * k_fnv_prime;
    }
#elif !CATENAE_DESIGN_SVF
    template <std::size_t K>
    std::uint64_t fold(std::uint64_t hash, const catenae::biquad_design<design_format, K>& d) noexcept {
        for (const auto& row : d.table()) {
            for (const auto c : row) {
                static_assert(sizeof c == 4, "a coefficient of 32 bits");
                std::uint32_t bits = 0;
                std::memcpy(&bits, &c, sizeof bits);
                hash ^= bits;
                hash *= k_fnv_prime;
            }
        }
        hash = (hash ^ d.tail_frames()) * k_fnv_prime;
        if constexpr (catenae::format_traits<design_format>::is_fixed_point) {
            hash = (hash ^ static_cast<std::uint64_t>(d.gain_shift())) * k_fnv_prime;
        }
        return hash;
    }
#else
    /// An svf design's rows and tails, folded.
    template <std::size_t K>
    std::uint64_t fold(std::uint64_t hash, const catenae::svf_design<design_format, K>& d) noexcept {
        for (const auto& row : d.rows()) {
            for (const auto c : row) {
                std::array<unsigned char, sizeof c> bytes{};
                std::memcpy(bytes.data(), &c, sizeof c);
                for (const unsigned char b : bytes) {
                    hash = (hash ^ b) * k_fnv_prime;
                }
            }
        }
        hash = (hash ^ d.tail_frames()) * k_fnv_prime;
        return (hash ^ d.practical_tail_frames()) * k_fnv_prime;
    }

#if CATENAE_DESIGN_SVF == 3 || CATENAE_DESIGN_SVF == 4
    /// A controlled design's rows, tails and clamp, folded.
    template <std::size_t K>
    std::uint64_t fold(std::uint64_t hash, const catenae::svf_controlled_design<design_format, K>& d) noexcept {
        hash = fold(hash, d.design());
        for (const auto c : {d.lowest(), d.highest(), d.rest()}) {
            std::array<unsigned char, sizeof c> bytes{};
            std::memcpy(bytes.data(), &c, sizeof c);
            for (const unsigned char b : bytes) {
                hash = (hash ^ b) * k_fnv_prime;
            }
        }
        return hash;
    }
#endif

    /// `x` in the type a designer works in: a template, so double's is no useless cast.
    template <typename R>
    constexpr R real_of(double x) noexcept {
        return static_cast<R>(x);
    }

#if CATENAE_DESIGN_SVF <= 2 || CATENAE_DESIGN_SVF == 5
    /// Whether a low-pass design's g is tan(pi f), within 1e-5 of it, or in fixed point within
    /// the last bit of its word where that is more.
    template <std::size_t K>
    bool near(const catenae::svf_design<design_format, K>& d, double g) noexcept {
        const bool   fixed = catenae::format_traits<design_format>::is_fixed_point;
        const double unit  = fixed ? 1.0 / 67108864.0 : 1.0;
        const double made  = static_cast<double>(d.rows()[0][0]) * unit;
        const double near  = fixed && unit > g * 1e-5 ? unit : g * 1e-5; // a word's last bit at least
        return made > g - near && made < g + near;
    }
#endif
#endif

} // namespace


namespace {

    bool s_ok = true; // every design made, and within its tolerance

#if CATENAE_DESIGN_CROSSOVER
    /// The design of crossovers from `lowest` up, each `ratio` times the one below it, made inside the
    /// markers and folded; `g` is tan(pi lowest).
    template <std::size_t Bands, std::size_t Order>
    std::uint64_t made_and_folded(std::uint64_t hash, float lowest, float ratio, double g) noexcept {
        using design = catenae::crossover_design<design_format, Bands, Order>;
        typename design::spec_type spec{};
        for (float& f : spec.frequency) {
            f = lowest;
            lowest *= ratio;
        }
        catenae_call_begin();
        const auto made = design::from_spec(spec);
        catenae_call_end();
        if (!made) {
            s_ok = false;
            return hash;
        }
        double first = static_cast<double>(made->g()[0]);
        if constexpr (catenae::format_traits<design_format>::is_fixed_point) {
            first /= 67108864.0; // Q5.26
        }
        s_ok = s_ok && first > g * (1.0 - 1e-5) && first < g * (1.0 + 1e-5);
        return fold(hash, *made);
    }
#elif CATENAE_DESIGN_FILTER_BANK
    /// The design of `list`, by its edges, made inside the markers and folded; `g` is its lowest band's.
    template <std::size_t Sections, std::size_t Bands>
    std::uint64_t made_and_folded(std::uint64_t hash, const catenae::normalized_bands<design_format, Bands>& list,
                                  double g) noexcept {
        using design = catenae::filter_bank_design<design_format, Bands, Sections>;
        static typename design::rows_type s_table{}; // a design past 512 bytes views it
        const auto                        spec = typename design::spec_type{}.with_bands(list);
        catenae_call_begin();
        const auto made = [&spec] {
            if constexpr (design::holds_by_value) {
                return design::from_spec(spec);
            }
            else {
                return design::from_spec(spec, s_table);
            }
        }();
        catenae_call_end();
        if (!made) {
            s_ok = false;
            return hash;
        }
        const double first = static_cast<double>(made->section(0, 0).g);
        s_ok               = s_ok && first > g * (1.0 - 1e-5) && first < g * (1.0 + 1e-5);
        return fold(hash, *made);
    }
#endif

} // namespace


// The counted region: callgrind's --toggle-collect names it on the host.
extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    std::uint64_t hash = k_fnv_basis;
#if CATENAE_DESIGN_CROSSOVER
    constexpr std::array<float, 3>  fs     = {0.001f, 0.05f, 0.2f};
    constexpr std::array<float, 3>  ratios = {4.0f, 2.0f, 1.25f};
    constexpr std::array<double, 3> gs     = {0.0031416029890561563, 0.15838444032453627, 0.7265425280053609};
    for (std::size_t i = 0; i < fs.size(); ++i) {
#if CATENAE_DESIGN_CROSSOVER == 2
        hash = made_and_folded<4, 2>(hash, fs[i], ratios[i], gs[i]);
        hash = made_and_folded<4, 3>(hash, fs[i], ratios[i], gs[i]);
#elif CATENAE_DESIGN_CROSSOVER == 3
        hash = made_and_folded<4, 16>(hash, fs[i], ratios[i], gs[i]);
#else
        hash = made_and_folded<2, 4>(hash, fs[i], ratios[i], gs[i]);
        hash = made_and_folded<4, 4>(hash, fs[i], ratios[i], gs[i]);
        hash = made_and_folded<5, 4>(hash, fs[i], ratios[i], gs[i]);
        hash = made_and_folded<3, 8>(hash, fs[i], ratios[i], gs[i]);
#endif
    }
#elif CATENAE_DESIGN_FILTER_BANK
    constexpr auto   octaves   = *catenae::at_rate<design_format>(*catenae::standard_bands<10>(31.5f, 16000.0f), 48000);
    constexpr auto   thirds    = *catenae::at_rate<design_format>(*catenae::standard_bands<31>(20.0f, 20000.0f), 48000);
    constexpr double g_octaves = 0.0020697095776218742;
    constexpr double g_thirds  = 0.00130589689350376;
    hash                       = made_and_folded<1>(hash, octaves, g_octaves);
    hash                       = made_and_folded<3>(hash, octaves, g_octaves);
    hash                       = made_and_folded<1>(hash, thirds, g_thirds);
    hash                       = made_and_folded<3>(hash, thirds, g_thirds);
#elif CATENAE_DESIGN_SVF == 5 && CATENAE_DESIGN_HERTZ
    using spec = catenae::svf_spec<design_format>;
    catenae_call_begin();
    const auto d = catenae::svf_design<design_format, 4>::from_spec(
        spec{}
            .with_response(catenae::svf_response::highpass)
            .with_frequency(real_of<typename spec::real>(CATENAE_DESIGN_HERTZ / 48000.0))
            .with_order(8));
    catenae_call_end();
    s_ok = d && near(*d, CATENAE_DESIGN_HERTZ == 100 ? 0.006545078152034019 : 0.0013089976866398909); // tan(pi f)
    hash = d ? fold(hash, *d) : hash;
#elif CATENAE_DESIGN_SVF == 5
    using spec = catenae::svf_spec<design_format>;
    using real = typename spec::real;
    // tan(pi f) at the four corners.
    constexpr std::array<double, 4> divisors = {2.0, 4.0, 8.0, 16.0};
    constexpr std::array<double, 4> gs       = {0.8540806854634666, 0.3689194771098271, 0.17857734201084857,
                                                0.08858794916436091};
    for (const std::uint32_t order : {1U, 3U, 5U, 7U}) {
        for (std::size_t i = 0; i < divisors.size(); ++i) {
            const spec cut = spec{}
                                 .with_response(catenae::svf_response::highpass)
                                 .with_frequency(real_of<real>(0.45 / divisors[i]))
                                 .with_order(order);
            catenae_call_begin();
            const auto d = catenae::svf_design<design_format, 4>::from_spec(cut);
            catenae_call_end();
            s_ok = s_ok && d && near(*d, gs[i]);
            hash = d ? fold(hash, *d) : hash;
        }
    }
#elif CATENAE_DESIGN_SVF == 2
    using spec = catenae::svf_spec<design_format>;
    using real = typename spec::real;
#if CATENAE_DESIGN_COUNT == 0
    constexpr double f = 0.01;
    constexpr double q = 0.7071;
    constexpr double g = 0.031426266043351152;
#elif CATENAE_DESIGN_COUNT == 1
    constexpr double f = 0.01;
    constexpr double q = 20.0;
    constexpr double g = 0.031426266043351152;
#else
    constexpr double f = 1e-4;
    constexpr double q = 100.0;
    constexpr double g = 3.1415927569440232e-4;
#endif
    catenae_call_begin();
    const auto made = catenae::svf_design<design_format, 1>::from_spec(
        spec{}.with_response(catenae::svf_response::lowpass).with_frequency(real_of<real>(f)).with_q(real_of<real>(q)));
    catenae_call_end();
    s_ok = made && near(*made, g);
    hash = made ? fold(hash, *made) : hash;
#elif CATENAE_DESIGN_SVF == 4
    using spec  = catenae::svf_spec<design_format>;
    using range = catenae::svf_control_range<design_format>;
    using real  = typename spec::real;
#if CATENAE_DESIGN_COUNT == 0
    constexpr double lowest  = 0.01;
    constexpr double highest = 0.4;
    constexpr double q       = 0.7071;
#elif CATENAE_DESIGN_COUNT == 1
    constexpr double lowest  = 0.01;
    constexpr double highest = 0.4;
    constexpr double q       = 20.0;
#else
    constexpr double lowest  = 1e-4;
    constexpr double highest = 0.01;
    constexpr double q       = 100.0;
#endif
    catenae_call_begin();
    const auto made = catenae::svf_controlled_design<design_format, 1>::from_spec(
        spec{}
            .with_response(catenae::svf_response::lowpass)
            .with_frequency(real_of<real>(lowest))
            .with_q(real_of<real>(q)),
        range{}.with_lowest_frequency(real_of<real>(lowest)).with_highest_frequency(real_of<real>(highest)));
    catenae_call_end();
    s_ok = static_cast<bool>(made);
    hash = made ? fold(hash, *made) : hash;
#elif CATENAE_DESIGN_SVF == 3
    using spec        = catenae::svf_spec<design_format>;
    using range       = catenae::svf_control_range<design_format>;
    using real        = typename spec::real;
    const spec  low   = spec{}.with_response(catenae::svf_response::lowpass).with_frequency(real_of<real>(0.05));
    const range wide  = range{}.with_lowest_frequency(real_of<real>(0.001)).with_highest_frequency(real_of<real>(0.2));
    const range shelf = range{}.with_lowest_frequency(real_of<real>(0.01)).with_highest_frequency(real_of<real>(0.2));
    catenae_call_begin();
    const auto one =
        catenae::svf_controlled_design<design_format, 1>::from_spec(low.with_q(real_of<real>(0.7071)), wide);
    catenae_call_end();
    catenae_call_begin();
    const auto two = catenae::svf_controlled_design<design_format, 2>::from_spec(
        low.with_response(catenae::svf_response::peak).with_resonance(real_of<real>(0.5)), wide);
    catenae_call_end();
    catenae_call_begin();
    const auto four =
        catenae::svf_controlled_design<design_format, 4>::from_spec(low.with_resonance(real_of<real>(0.9)), wide);
    catenae_call_end();
    catenae_call_begin();
    const auto bell = catenae::svf_controlled_design<design_format, 1>::from_spec(
        low.with_response(catenae::svf_response::bell).with_q(real_of<real>(2.0)).with_gain_db(real_of<real>(6.0)),
        wide);
    catenae_call_end();
    catenae_call_begin();
    const auto morph = catenae::svf_controlled_design<design_format, 1>::from_spec(
        low.with_response(catenae::svf_response::morph).with_q(real_of<real>(2.0)).with_position(real_of<real>(0.3)),
        wide);
    catenae_call_end();
    catenae_call_begin();
    const auto high =
        catenae::svf_controlled_design<design_format, 1>::from_spec(low.with_response(catenae::svf_response::high_shelf)
                                                                        .with_q(real_of<real>(2.0))
                                                                        .with_gain_db(real_of<real>(12.0)),
                                                                    shelf);
    catenae_call_end();
    s_ok = one && two && four && bell && morph && high;
    if (s_ok) {
        hash = fold(fold(fold(fold(fold(fold(hash, *one), *two), *four), *bell), *morph), *high);
    }
#elif CATENAE_DESIGN_SVF
    using spec                         = catenae::svf_spec<design_format>;
    using real                         = typename spec::real;
    constexpr std::array<double, 3> fs = {0.001, 0.05, 0.2};
    constexpr std::array<double, 3> gs = {0.0031416029890561563, 0.15838444032453627, 0.7265425280053609};
    for (std::size_t i = 0; i < fs.size(); ++i) {
        const spec low = spec{}.with_response(catenae::svf_response::lowpass).with_frequency(real_of<real>(fs[i]));
        catenae_call_begin();
        const auto one = catenae::svf_design<design_format, 1>::from_spec(low.with_q(real_of<real>(0.7071)));
        catenae_call_end();
        catenae_call_begin();
        const auto two = catenae::svf_design<design_format, 2>::from_spec(
            low.with_response(catenae::svf_response::peak).with_resonance(real_of<real>(0.5)));
        catenae_call_end();
        catenae_call_begin();
        const auto four = catenae::svf_design<design_format, 4>::from_spec(low.with_resonance(real_of<real>(0.9)));
        catenae_call_end();
        catenae_call_begin();
        const auto bell = catenae::svf_design<design_format, 1>::from_spec(
            low.with_response(catenae::svf_response::bell).with_q(real_of<real>(2.0)).with_gain_db(real_of<real>(6.0)));
        catenae_call_end();
        catenae_call_begin();
        const auto morph =
            catenae::svf_design<design_format, 1>::from_spec(low.with_response(catenae::svf_response::morph)
                                                                 .with_q(real_of<real>(2.0))
                                                                 .with_position(real_of<real>(0.3)));
        catenae_call_end();
        s_ok = s_ok && one && two && four && bell && morph;
        if (one && two && four && bell && morph) {
            s_ok = s_ok && near(*one, gs[i]) && near(*four, gs[i]);
            hash = fold(fold(fold(fold(fold(hash, *one), *two), *four), *bell), *morph);
        }
    }
#elif CATENAE_DESIGN_CUT == 0 && CATENAE_DESIGN_SECTIONS == 0
    constexpr std::array<catenae::biquad_response, 9> responses = {
        catenae::biquad_response::lowpass,        catenae::biquad_response::highpass,
        catenae::biquad_response::bandpass_skirt, catenae::biquad_response::bandpass_peak,
        catenae::biquad_response::notch,          catenae::biquad_response::allpass,
        catenae::biquad_response::peaking,        catenae::biquad_response::low_shelf,
        catenae::biquad_response::high_shelf};
    for (const catenae::biquad_response r : responses) {
        for (const double f0 : {0.05, 0.2}) {
            catenae_call_begin();
            const auto d = catenae::biquad_design<design_format>::from_spec({r, f0, 2.0, 6.0});
            catenae_call_end();
            hash = d ? fold(hash, *d) : hash;
        }
    }
#elif CATENAE_DESIGN_CUT && CATENAE_DESIGN_HERTZ
    catenae_call_begin();
    const auto d = catenae::butterworth_design<design_format, CATENAE_DESIGN_CUT>::from_spec(
        {CATENAE_DESIGN_HERTZ / 48000.0, catenae::butterworth_response::highpass, CATENAE_DESIGN_CUT});
    catenae_call_end();
    s_ok = s_ok && d.has_value();
    hash = d ? fold(hash, *d) : hash;
#elif CATENAE_DESIGN_CUT
    for (const std::uint32_t below : {7U, 5U, 3U, 1U, 0U}) {
        for (const double divisor : {2.0, 4.0, 8.0, 16.0}) {
            catenae_call_begin();
            const auto d = catenae::butterworth_design<design_format, CATENAE_DESIGN_CUT>::from_spec(
                {0.45 / divisor, catenae::butterworth_response::highpass, CATENAE_DESIGN_CUT - below});
            catenae_call_end();
            s_ok = s_ok && d.has_value();
            hash = d ? fold(hash, *d) : hash;
        }
    }
#else
    for (const double divisor : {2.0, 4.0, 8.0, 16.0}) {
        catenae_call_begin();
        const auto d = catenae::butterworth_design<design_format, 2 * CATENAE_DESIGN_SECTIONS>::from_spec(
            catenae::butterworth_spec{0.45 / divisor});
        catenae_call_end();
        hash = d ? fold(hash, *d) : hash;
    }
#endif
    return hash;
}


int main() {
    const std::uint64_t hash = catenae_host_counted();
    const auto          high = static_cast<std::uint32_t>(hash / 4294967296ull);
    const auto          low  = static_cast<std::uint32_t>(hash % 4294967296ull);
    std::printf("CATENAE_ICOUNT_DONE ok=%d checksum=%08" PRIx32 "%08" PRIx32 "\n", s_ok ? 1 : 0, high, low);
    return s_ok ? 0 : 1;
}
