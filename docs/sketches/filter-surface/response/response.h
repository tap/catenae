/// @file response.h
/// @brief A design's complex response and its group delay at one frequency (a sketch, revised).
//
// Copyright 2026 Timothy Place
//
// response_at(design, frequency) is H(e^{j 2 pi f}) of the words the design holds, in exact
// arithmetic up to the reading's own rounding; group_delay_at(design, frequency) is its delay in
// frames. The frequency is in cycles per sample, a float or a double, the type the reading works in
// and returns; any finite one is read, folded onto 0 to 1/2; one that is not finite fails
// check::argument_out_of_range. A reading is not the spec's curve, and it leaves out what the
// stage's own rounding of each frame adds (README.md, "What a reading is").
//
// What answers: biquad_design (so a Butterworth's and the K-weighting's), svf_design,
// ramped_biquad_design by its goal, gain_design, fir_design by its sum, fft_fir_design from its bins
// (the response alone, at a cost in proportion to its transform), and svf_controlled_design at a
// control, which is its own type: response_at(design, at_control(c), f).

#ifndef CATENAE_RESPONSE_H
#define CATENAE_RESPONSE_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>

#include "catenae/biquad_design.h"
#include "catenae/check.h"
#include "catenae/detail/response_kernel.h"
#include "catenae/fft_fir_design.h"
#include "catenae/fir_design.h"
#include "catenae/gain.h"
#include "catenae/namespace.h"
#include "catenae/ramped_biquad.h"
#include "catenae/sample_format.h"
#include "catenae/sample_traits.h"
#include "catenae/svf_controlled_design.h"
#include "catenae/svf_design.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// z^-1 at a point: ((q^2 - p^2) - 2 j p q) / (q^2 + p^2).
    template <typename R>
    constexpr complex<R> response_back(response_point<R> at) noexcept {
        const R qq  = at.q * at.q;
        const R pp  = at.p * at.p;
        const R one = R{1} / (qq + pp);
        return {(qq - pp) * one, -(R{2} * at.p * at.q) * one};
    }

    /// An FIR's sum over its taps, by Horner.
    template <typename R, typename C>
    constexpr complex<R> fir_response(const C* taps, std::size_t count, response_point<R> at) noexcept {
        const complex<R> back = response_back(at);
        complex<R>       h    = {R{0}, R{0}};
        for (std::size_t i = count; i-- > 0;) {
            const complex<R> turned = response_product(h, back);
            h                       = {turned.re + static_cast<R>(taps[i]), turned.im};
        }
        return h;
    }

    /// An FIR's delay: Re(S1 / S0), S_m the sum of n^m h[n] z^-n. Where S0 is nothing beside the
    /// sum of its terms' magnitudes (within 2 Taps of R's epsilon: a zero on the circle, or a
    /// stopband the reading cannot resolve) it is the limit there, Re(S_{m+1} / ((m + 1) S_m)) for
    /// the first m, to 3, whose sum is something: (Taps - 1) / 2 at each zero of a mean or a comb.
    template <typename R, typename C>
    constexpr R fir_delay(const C* taps, std::size_t count, response_point<R> at) noexcept {
        const complex<R> back = response_back(at);
        const R          tol  = static_cast<R>(2 * count) * std::numeric_limits<R>::epsilon();
        for (unsigned m = 0;; ++m) {
            complex<R> low   = {R{0}, R{0}};
            complex<R> high  = {R{0}, R{0}};
            R          terms = R{0};
            for (std::size_t i = count; i-- > 0;) {
                const R n = static_cast<R>(i);
                R       w = static_cast<R>(taps[i]);
                for (unsigned j = 0; j < m; ++j) {
                    w *= n;
                }
                const complex<R> a = response_product(low, back);
                const complex<R> b = response_product(high, back);
                low                = {a.re + w, a.im};
                high               = {b.re + w * n, b.im};
                terms += response_abs(w);
            }
            const R mag = low.re * low.re + low.im * low.im;
            if (mag > tol * terms * (tol * terms) || m == 3) {
                return mag > R{0} ? (high.re * low.re + high.im * low.im) / (mag * static_cast<R>(m + 1)) : R{0};
            }
        }
    }

    /// 1 / the units of a fixed design's level or bin, as R.
    template <typename R>
    inline constexpr R k_q27 = static_cast<R>(7.450580596923828125e-9); // 2^-27
    template <typename R>
    inline constexpr R k_q29 = static_cast<R>(1.862645149230957031e-9); // 2^-29

} // namespace detail


/// The response of `design` at `frequency`, cycles per sample: H(e^{j 2 pi f}).
template <typename S, std::size_t Sections, typename R>
constexpr complex<R> response_at(const biquad_design<S, Sections>& design, R frequency) noexcept {
    const complex<R> h = detail::biquad_rows_response(design.table().data(), Sections,
                                                      detail::response_point_at(frequency));
    const R          k = static_cast<R>(1u << static_cast<unsigned>(design.gain_shift()));
    return {h.re * k, h.im * k};
}

/// The group delay of `design` at `frequency`, in frames.
template <typename S, std::size_t Sections, typename R>
constexpr R group_delay_at(const biquad_design<S, Sections>& design, R frequency) noexcept {
    return detail::biquad_rows_delay(design.table().data(), Sections, detail::response_point_at(frequency));
}

template <typename S, std::size_t Sections, typename R>
constexpr complex<R> response_at(const svf_design<S, Sections>& design, R frequency) noexcept {
    return detail::svf_rows_response(design.rows().data(), design.derived().data(), Sections,
                                     detail::response_point_at(frequency));
}

template <typename S, std::size_t Sections, typename R>
constexpr R group_delay_at(const svf_design<S, Sections>& design, R frequency) noexcept {
    return detail::svf_rows_delay(design.rows().data(), design.derived().data(), Sections,
                                  detail::response_point_at(frequency));
}

/// A ramped design's: its goal filter's.
template <typename S, std::size_t Sections, typename R>
constexpr complex<R> response_at(const ramped_biquad_design<S, Sections>& design, R frequency) noexcept {
    return response_at(design.filter, frequency);
}

template <typename S, std::size_t Sections, typename R>
constexpr R group_delay_at(const ramped_biquad_design<S, Sections>& design, R frequency) noexcept {
    return group_delay_at(design.filter, frequency);
}

/// A gain's: its level at every frequency, with no delay. The frequency is read, so that one that
/// is not finite is refused here as it is everywhere.
template <typename S, typename R>
constexpr complex<R> response_at(const gain_design<S>& design, R frequency) noexcept {
    static_cast<void>(detail::response_point_at(frequency));
    if constexpr (format_traits<S>::is_fixed_point) {
        return {static_cast<R>(design.level) * detail::k_q27<R>, R{0}};
    }
    else {
        return {static_cast<R>(design.level), R{0}};
    }
}

template <typename S, typename R>
constexpr R group_delay_at(const gain_design<S>&, R frequency) noexcept {
    static_cast<void>(detail::response_point_at(frequency));
    return R{0};
}

/// An FIR's: the sum over its taps.
template <typename S, std::size_t Taps, fir_phase Phase, typename R>
constexpr complex<R> response_at(const fir_design<S, Taps, Phase>& design, R frequency) noexcept {
    const complex<R> h     = detail::fir_response(design.data(), Taps, detail::response_point_at(frequency));
    R                scale = R{1};
    if constexpr (format_traits<S>::is_fixed_point) {
        scale = static_cast<R>(1.0 / sample_traits<storage_t<S>>::coeff_scale);
    }
    return {h.re * scale, h.im * scale};
}

/// An FIR's delay: (Taps - 1) / 2 at linear phase, with no sum; else from its taps.
template <typename S, std::size_t Taps, fir_phase Phase, typename R>
constexpr R group_delay_at(const fir_design<S, Taps, Phase>& design, R frequency) noexcept {
    const detail::response_point<R> at = detail::response_point_at(frequency);
    if constexpr (Phase == fir_phase::linear) {
        static_cast<void>(at);
        static_cast<void>(design);
        return static_cast<R>(Taps - 1) * static_cast<R>(0.5);
    }
    else {
        return detail::fir_delay<R>(design.data(), Taps, at);
    }
}

/// An FFT FIR's, from its Hop + 1 bins alone. The bins are the spectrum of at most N = 2 Hop taps,
/// so they determine the response everywhere: H(z) = (1 / N) sum over k of X_k (1 - u_k^N) /
/// (1 - u_k), u_k = z^-1 at f - k / N, each read at its own point, and u_k^N = z^-1 at N f for
/// every k, read there too (N f is exact, N being a power of two). The bin nearest the frequency
/// takes the quotient as the product of (1 + u^(2^i)), i below log2 N, which does not cancel beside
/// the bin. Its cost is in proportion to N: a point and one division a bin.
template <typename S, std::size_t Taps, std::size_t Hop, fir_phase Phase, typename R>
constexpr complex<R> response_at(const fft_fir_design<S, Taps, Hop, Phase>& design, R frequency) noexcept {
    constexpr std::size_t n = 2 * Hop;
    static_cast<void>(detail::response_point_at(frequency)); // refuses one that is not finite
    const R           f       = detail::response_folded(frequency);
    const R           bin     = R{1} / static_cast<R>(n); // exact
    const auto        beside  = static_cast<std::size_t>(detail::response_abs(f) * static_cast<R>(n) + static_cast<R>(0.5));
    const std::size_t nearest = f < R{0} ? (n - beside) % n : beside;
    // 1 - z^-1 at a point is 2 p (p + j q) / (p^2 + q^2), and its reciprocal 1/2 - j q / (2 p):
    // neither subtracts from 1.
    const detail::response_point<R> whole = detail::response_point_at(f * static_cast<R>(n));
    const R                         twice = R{2} * whole.p / (whole.p * whole.p + whole.q * whole.q);
    const complex<R>                rest  = {twice * whole.p, twice * whole.q}; // 1 - u_k^N, the same for every k
    const auto*                     bins  = design.data();
    complex<R>                      sum   = {R{0}, R{0}};
    for (std::size_t k = 0; k < n; ++k) {
        const std::size_t               from  = k <= Hop ? k : n - k;
        const complex<R>                value = {static_cast<R>(bins[from].re),
                                                 k <= Hop ? static_cast<R>(bins[from].im) : -static_cast<R>(bins[from].im)};
        const R                         away  = f - static_cast<R>(k) * bin;
        const detail::response_point<R> at    = detail::response_point_at(away);
        complex<R>                      quot  = {R{1}, R{0}};
        if (k == nearest) {
            // 1 + u^(2^i), each u^(2^i) read at 2^i (f - k / N), which is exact: 2 q (q - j p) / (p^2 + q^2).
            R times = R{1};
            for (std::size_t i = n; i > 1; i /= 2) {
                const detail::response_point<R> here = detail::response_point_at(away * times);
                const R                         two  = R{2} * here.q / (here.p * here.p + here.q * here.q);
                quot  = detail::response_product(quot, complex<R>{two * here.q, -two * here.p});
                times = times + times;
            }
        }
        else {
            quot = detail::response_product(rest, complex<R>{static_cast<R>(0.5), -at.q / (at.p + at.p)});
        }
        const complex<R> term = detail::response_product(value, quot);
        sum                   = {sum.re + term.re, sum.im + term.im};
    }
    // A floating design's bins are the spectrum times 2 / N; a fixed one's are Q2.29.
    const R scale = format_traits<S>::is_fixed_point ? detail::k_q29<R> / static_cast<R>(n) : static_cast<R>(0.5);
    return {sum.re * scale, sum.im * scale};
}


/// A control's value where a controlled design is read: a type of its own, so that it is never
/// taken for the frequency beside it.
template <typename T>
struct held_control {
    T value;
};

/// `value` as the control a controlled design is read at.
template <typename T>
constexpr held_control<T> at_control(T value) noexcept {
    return {value};
}

namespace detail {

    /// The section of a controlled design at a control: the row with the `g` the stage's frame
    /// makes of it, clamped as the stage clamps, and the pair it derives.
    template <typename R, typename S, std::size_t Sections>
    constexpr s_section<R> controlled_section(const svf_controlled_design<S, Sections>&                 design,
                                              typename svf_controlled_design<S, Sections>::control_type control,
                                              std::size_t                                               i) noexcept {
        const auto held =
            control >= design.lowest() ? (control <= design.highest() ? control : design.highest()) : design.lowest();
        auto row = design.design().rows()[i];
        if constexpr (format_traits<S>::is_fixed_point) {
            row[0] = svf_times_factor(svf_fit_g_q26(held), design.factor());
        }
        else {
            row[0] = svf_fit_g(held) * design.factor();
        }
        return section_of_svf<R>(row, svf_derived(row[0], row[1]));
    }

} // namespace detail

/// A controlled filter's, its corner held at a control: `response_at(design, at_control(c), f)`.
template <typename S, std::size_t Sections, typename R>
constexpr complex<R>
response_at(const svf_controlled_design<S, Sections>&                               design,
            held_control<typename svf_controlled_design<S, Sections>::control_type> control, R frequency) noexcept {
    const detail::response_point<R> at = detail::response_point_at(frequency);
    complex<R>                      h  = {R{1}, R{0}};
    for (std::size_t i = 0; i < Sections; ++i) {
        h = detail::response_product(
            h, detail::section_response(detail::controlled_section<R>(design, control.value, i), at));
    }
    return h;
}

template <typename S, std::size_t Sections, typename R>
constexpr R group_delay_at(const svf_controlled_design<S, Sections>&                               design,
                           held_control<typename svf_controlled_design<S, Sections>::control_type> control,
                           R                                                                       frequency) noexcept {
    const detail::response_point<R> at  = detail::response_point_at(frequency);
    R                               sum = R{0};
    for (std::size_t i = 0; i < Sections; ++i) {
        sum += detail::section_delay(detail::controlled_section<R>(design, control.value, i), at);
    }
    return sum;
}

/// Two responses one after the other: what runs in a chain.
template <typename R>
constexpr complex<R> in_series(complex<R> first, complex<R> second) noexcept {
    return detail::response_product(first, second);
}


CATENAE_END_NAMESPACE

#endif // CATENAE_RESPONSE_H
