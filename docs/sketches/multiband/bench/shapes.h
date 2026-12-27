// Copyright 2026 Timothy Place

/// @file shapes.h
/// @brief Every type counted here and its constant design, shared by the rows, the code images and the
/// byte counts.
///
/// Throwaway (docs/sketches/multiband). The crossovers' frequencies are evenly spaced in the logarithm
/// from 100 Hz to 8 kHz at 48 kHz, 1 kHz alone at two bands: crossover/workload.cpp's, so a bare row
/// here and there print one checksum. No design here runs a designer.

#ifndef SKETCH_BENCH_SHAPES_H
#define SKETCH_BENCH_SHAPES_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

#include "bank_tables.h"
#include "catenae/catenae.h"
#include "rows.h"
#include "sketch/band_meter.h"
#include "sketch/band_sum.h"
#include "sketch/crossover.h"
#include "sketch/each_band.h"
#include "sketch/filter_bank.h"
#include "sketch/multiband.h"
#if SK_HAS_CATEDYN
#include "bus_tables.h"
#include "catedyn/compressor.h"
#include "dynamics_tables.h"
#endif

namespace shapes {

    using sketch::redesign;

    // --- The crossover ----------------------------------------------------------------------------

    /// The n-th root by Newton's steps: a constant expression has no maths library.
    constexpr double root_of(double x, std::size_t n) noexcept {
        double r = 1.0;
        for (int pass = 0; pass < 200; ++pass) {
            double power = 1.0;
            for (std::size_t i = 0; i + 1 < n; ++i) {
                power *= r;
            }
            r -= (power * r - x) / (static_cast<double>(n) * power);
        }
        return r;
    }

    /// The crossovers, each `shift` thirds of an octave up.
    template <std::size_t Bands, std::size_t Order>
    constexpr sketch::crossover_design<float, Bands, Order> split_at(int shift = 0) noexcept {
        using filter = sketch::crossover_design<float, Bands, Order>;
        typename filter::gs_type g{};
        double                   ratio = 1.0;
        double                   hertz = 1000.0;
        if constexpr (Bands > 2) {
            ratio = root_of(80.0, Bands - 2);
            hertz = 100.0;
        }
        for (int i = 0; i < shift; ++i) {
            hertz *= 1.2599210498948732;
        }
        for (float& at : g) {
            at = sketch::g_fit(static_cast<float>(hertz / 48000.0));
            hertz *= ratio;
        }
        // The numbers beside the words are nothing a row reads.
        return filter::from_table(g, {8.0f, 8.0f, 1600, 210, 1.0e-33f});
    }

    /// The frames a ramp takes (rows.h).
    inline constexpr std::uint32_t ramp_frames = SK_RAMP;

    template <std::size_t Ch, std::size_t Bands, std::size_t Order, redesign Form>
    using split = sketch::crossover<float, Ch, Bands, Order, Form>;

    template <std::size_t Ch, std::size_t Bands, std::size_t Order, redesign Form>
    constexpr typename split<Ch, Bands, Order, Form>::design_type split_design(int shift = 0) noexcept {
        if constexpr (Form == redesign::ramps) {
            return {split_at<Bands, Order>(shift), ramp_frames};
        }
        else {
            return split_at<Bands, Order>(shift);
        }
    }

    // --- Stages in the bands ----------------------------------------------------------------------

    template <std::size_t Ch>
    inline constexpr catenae::gain<float, Ch> half_of{0.5f, 0};

    inline constexpr catenae::gain<float, 2> half = half_of<2>;

    template <typename Stage, std::size_t... I>
    constexpr auto flat(const Stage& stage, std::index_sequence<I...>) noexcept {
        return sketch::each_band{(static_cast<void>(I), stage)...};
    }

    /// parallel{a, parallel{b, ...}}, what each_band{a, b, ...} stands in for.
    template <std::size_t N, typename Stage>
    constexpr auto nested(const Stage& stage) noexcept {
        if constexpr (N == 1) {
            return stage;
        }
        else {
            return catenae::parallel{stage, nested<N - 1>(stage)};
        }
    }

    /// The parallels nested in halves, parallel{parallel{a, b}, parallel{c, d}}.
    template <std::size_t N, typename Stage>
    constexpr auto balanced(const Stage& stage) noexcept {
        if constexpr (N == 1) {
            return stage;
        }
        else {
            return catenae::parallel{balanced<N / 2>(stage), balanced<N - N / 2>(stage)};
        }
    }

    template <typename Crossover, typename Stage, std::size_t... I>
    constexpr auto alike(const Crossover& crossover, const Stage& stage, std::index_sequence<I...>) noexcept {
        return sketch::multiband_of(crossover, (static_cast<void>(I), stage)...);
    }

    /// A multiband of `Bands` stages alike.
    template <std::size_t Ch, std::size_t Bands, std::size_t Order, redesign Form, typename Stage>
    constexpr auto multiband(const Stage& stage) noexcept {
        return alike(split<Ch, Bands, Order, Form>{split_design<Ch, Bands, Order, Form>()}, stage,
                     std::make_index_sequence<Bands>{});
    }

    template <std::size_t Ch, std::size_t Bands, std::size_t Order, redesign Form>
    constexpr auto split_sum() noexcept {
        return catenae::chain(split<Ch, Bands, Order, Form>{split_design<Ch, Bands, Order, Form>()})
               | sketch::band_sum<float, Ch, Bands>{};
    }

    // --- Two bands as they are composed today ------------------------------------------------------

    /// A cookbook low-pass or high-pass at 1 kHz and Q 1/sqrt(2), the bilinear transform's row, `Sections`
    /// times over.
    template <std::size_t Sections>
    constexpr catenae::biquad<float, 2, Sections> cookbook(bool high) noexcept {
        using design                                       = catenae::biquad_design<float, Sections>;
        const double                                    g  = sketch::g_fit(1000.0 / 48000.0);
        const double                                    k  = 1.4142135623730951;
        const double                                    a0 = 1.0 + k * g + g * g;
        const double                                    b  = (high ? 1.0 : g * g) / a0;
        std::array<typename design::row_type, Sections> rows{};
        for (auto& row : rows) {
            row = {static_cast<float>(b), static_cast<float>(high ? -2.0 * b : 2.0 * b), static_cast<float>(b),
                   static_cast<float>(2.0 * (g * g - 1.0) / a0), static_cast<float>((1.0 - k * g + g * g) / a0)};
        }
        return catenae::biquad<float, 2, Sections>{design::from_table(rows, {8.0f, 8.0f, 1600, 210, 1.0e-33f})};
    }

    template <typename Low, typename High>
    constexpr auto two_bands(const Low& low, const High& high) noexcept {
        return catenae::mix<float, 2, 4>({1, 0, 0, 1, 1, 0, 0, 1}, 0)
               | catenae::parallel<Low, High, catenae::align::by_caller>(low, high)
               | catenae::mix<float, 4, 2>({1, 0, 1, 0, 0, 1, 0, 1}, 0);
    }

    /// catedyn's tests/test_multiband.cpp: `mix` to four channels, a band a pair of sections and then the
    /// stage in `parallel`, and `mix` to two.
    template <typename Stage>
    constexpr auto today(const Stage& stage) noexcept {
        return two_bands(cookbook<1>(false) | cookbook<1>(false) | stage,
                         cookbook<1>(true) | cookbook<1>(true) | stage);
    }

    /// The same with a band's two sections in one biquad.
    template <typename Stage>
    constexpr auto today_two(const Stage& stage) noexcept {
        return two_bands(cookbook<2>(false) | stage, cookbook<2>(true) | stage);
    }

    // --- The library's own, for scale --------------------------------------------------------------

    /// bench/icount/svf_main.cpp's svf_4.
    constexpr auto svf_4() noexcept {
        return catenae::chain(catenae::svf<float, 2, 4>{
            catenae::svf_design<float, 4>::from_table({{{0.324919701f, 1.9615705f, 0.0f, 0.0f, 1.0f},
                                                        {0.324919701f, 1.66293919f, 0.0f, 0.0f, 1.0f},
                                                        {0.324919701f, 1.11114049f, 0.0f, 0.0f, 1.0f},
                                                        {0.324919701f, 0.390180618f, 0.0f, 0.0f, 1.0f}}},
                                                      {7.88784266f, 7.8188014f, 1579, 205, 5.34408844e-34f}, 0)});
    }

    // --- The banks and the meter -------------------------------------------------------------------

    template <std::size_t Bands, std::size_t Sections>
    constexpr const sketch::filter_bank_table<float, Bands, Sections>& table_of() noexcept {
        if constexpr (Bands == 10) {
            return octaves_10x1;
        }
        else if constexpr (Bands == 24) {
            return q20_24x1;
        }
        else if constexpr (Sections == 1) {
            return thirds_31x1;
        }
        else {
            return thirds_31x3;
        }
    }

    /// The bands a ramping row moves to and back from: the same centres at a Q of 8, as
    /// bank/ramp_workload.cpp's are.
    template <std::size_t Bands, std::size_t Sections>
    constexpr const sketch::filter_bank_table<float, Bands, Sections>& other_table_of() noexcept {
        if constexpr (Bands == 10) {
            return octaves_10x1_q8;
        }
        else if constexpr (Sections == 1) {
            return thirds_31x1_q8;
        }
        else {
            return thirds_31x3_q8;
        }
    }

    template <std::size_t Bands, std::size_t Sections>
    constexpr sketch::filter_bank_design<float, Bands, Sections> bank_design() noexcept {
        constexpr const auto& t = table_of<Bands, Sections>();
        return sketch::filter_bank_design<float, Bands, Sections>::from_table(t.sections, t.numbers);
    }

    template <std::size_t Ch, std::size_t Bands, std::size_t Sections, redesign Form>
    using bank = sketch::filter_bank<float, Ch, Bands, Sections, Form>;

    /// A form's design over the counted table, or over the other one.
    template <std::size_t Ch, std::size_t Bands, std::size_t Sections, redesign Form>
    constexpr typename bank<Ch, Bands, Sections, Form>::design_type bank_design_of(int other = 0) noexcept {
        if constexpr (Form == redesign::ramps) {
            using design  = typename bank<Ch, Bands, Sections, Form>::design_type;
            const auto& t = other != 0 ? other_table_of<Bands, Sections>() : table_of<Bands, Sections>();
            return design::from_table(t.sections, t.numbers, ramp_frames);
        }
        else {
            static_cast<void>(other);
            return bank_design<Bands, Sections>();
        }
    }

    template <std::size_t Ch, std::size_t Bands, std::size_t Sections>
    using meter = sketch::band_meter<float, Ch, Bands, Sections>;

    template <std::size_t Ch, std::size_t Bands, std::size_t Sections>
    constexpr auto metered() noexcept {
        return catenae::tap<Ch, meter<Ch, Bands, Sections>>{meter<Ch, Bands, Sections>{
            sketch::band_meter_design<float, Bands, Sections>::from_table(bank_design<Bands, Sections>(), meter_fast)}};
    }

} // namespace shapes

#endif // SKETCH_BENCH_SHAPES_H
