// Copyright 2026 Timothy Place

/// @file multiband_support.h
/// @brief What the multiband's tests and programs share: crossovers of N bands with the frequencies
/// spread evenly in octaves, N alike bands from one stage, and a chain's response.
///
/// Throwaway (docs/sketches/multiband).

#ifndef SKETCH_HOLDER_MULTIBAND_SUPPORT_H
#define SKETCH_HOLDER_MULTIBAND_SUPPORT_H

#include <cmath>
#include <complex>
#include <utility>

#include "holder_support.h"
#include "sketch/multiband.h"

namespace holder_test {

    inline constexpr double k_rate = 48000.0;

    /// A count as printf takes it on every target: newlib's does not read `%zu`.
    inline unsigned long count(std::size_t n) {
        return static_cast<unsigned long>(n);
    }

    /// Crossovers at `lowest` Hz and every `ratio` up from it.
    template <typename S, std::size_t Bands>
    sketch::crossover_spec<S, Bands> splits(double lowest, double ratio) {
        std::array<S, Bands - 1> f{};
        double                   hz = lowest;
        for (S& at : f) {
            at = static_cast<S>(hz / k_rate);
            hz *= ratio;
        }
        return sketch::crossover_spec<S, Bands>{}.with_frequency(f);
    }

    /// Which form a crossover is.
    template <typename Crossover>
    struct form_of;
    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Order, sketch::redesign Form>
    struct form_of<sketch::crossover<S, Ch, Bands, Order, Form>> {
        static constexpr sketch::redesign value = Form;
    };

    /// A crossover of `Bands` in either form, 120 Hz to at most 7.7 kHz. The moving form's length is
    /// always written: these jump.
    template <typename Crossover>
    Crossover crossed(double lowest = 120.0, double ratio = 2.0) {
        const auto spec = splits<typename Crossover::input_port::value_type, Crossover::bands>(lowest, ratio);
        if constexpr (form_of<Crossover>::value == sketch::redesign::ramps) {
            return Crossover::from_spec(spec, 0).value();
        }
        else {
            return Crossover::from_spec(spec).value();
        }
    }

    /// A stage's type at every index, and a multiband of one stage in every band: how a library's own
    /// alias and maker over a count of bands are written.
    template <typename Stage, std::size_t>
    using repeated = Stage;

    template <typename Crossover, typename Stage, std::size_t... I>
    constexpr auto alike(const Crossover& crossover, const Stage& stage, std::index_sequence<I...>) noexcept {
        return sketch::multiband_of(crossover, (static_cast<void>(I), stage)...);
    }

    template <typename Crossover, typename Stage>
    constexpr auto alike(const Crossover& crossover, const Stage& stage) noexcept {
        return alike(crossover, stage, std::make_index_sequence<Crossover::bands>{});
    }

    /// A chain's response to an impulse on channel 0, read on channel `heard`, `frames` frames of it.
    template <typename C>
    std::vector<double> impulse(const C& c, std::size_t frames, std::size_t heard = 0) {
        using value                 = typename C::input_port::value_type;
        constexpr std::size_t in_ch = C::input_port::values_per_frame;
        std::vector<value>    in(frames * in_ch, value{});
        if (!in.empty()) {
            in.front() = value{1};
        }
        std::vector<double> h;
        for (const value v : channels(run(c, in, 64), C::output_port::values_per_frame, heard, 1)) {
            h.push_back(static_cast<double>(v));
        }
        return h;
    }

    /// The transform of an impulse response at `hz`.
    inline std::complex<double> response(const std::vector<double>& h, double hz) {
        const std::complex<double> step = std::polar(1.0, -6.283185307179586476925 * hz / k_rate);
        std::complex<double>       z    = 1.0;
        std::complex<double>       sum  = 0.0;
        for (std::size_t n = 0; n < h.size(); ++n) {
            sum += h[n] * z;
            z = n % 1024 == 1023 ? std::polar(1.0, -6.283185307179586476925 * hz / k_rate * static_cast<double>(n + 1))
                                 : z * step;
        }
        return sum;
    }

    inline double decibels(double magnitude) {
        return 20.0 * std::log10(magnitude);
    }

} // namespace holder_test

#endif // SKETCH_HOLDER_MULTIBAND_SUPPORT_H
