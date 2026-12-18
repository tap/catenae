/// @file frequency.h
/// @brief `cycles_per_sample` and `fraction_of_nyquist`: a frequency in hertz, in each unit the library takes one in.
///
/// A frequency is written in one of two units, told apart by what takes it. A design or a spec
/// takes cycles per sample, hertz over the rate, 1/2 at Nyquist. A control of `unit::frequency`
/// (`catenae/unit.h`) takes a fraction of Nyquist, hertz over half the rate, 1 at Nyquist. The
/// wrong one compiles and sounds an octave off, so each has a function named by what it returns:
/// `tone_design<float>{}.with_frequency(cycles_per_sample(440.0, rate))`, and
/// `pitch[i] = fraction_of_nyquist(hertz, rate)`. Each is one division in the type `hertz` is
/// written in, `float` or `double`, which is the type it returns, so a `float` frequency is made
/// with no `double` arithmetic; the rate is any number, a host's `unsigned` or `double`, and is
/// converted to that type first, with no warning at the call. Neither checks anything: what takes
/// the result says what it accepts. In fixed point a frequency control is q31, which neither
/// makes.
///
/// | Contract              |                                                                         |
/// |-----------------------|-------------------------------------------------------------------------|
/// | `cycles_per_sample`   | hertz / rate: what a design or a spec takes, 1/2 at Nyquist             |
/// | `fraction_of_nyquist` | 2 hertz / rate: what a control of `unit::frequency` takes, 1 at Nyquist |
/// | Type                  | `hertz`'s, `float` or `double`: the result's and the arithmetic's       |
/// | Rate                  | any arithmetic type, converted to `hertz`'s type                        |
/// | Rounding              | one division, correctly rounded; the doubling is exact                  |
/// | Constant              | `constexpr` and `noexcept`; no maths library                            |
/// | Refused               | `hertz` of any other type, an integer's among them; a rate not a number |
/// | Not                   | a check of the range, or a frequency control's q31 in fixed point       |
///
/// Its requirements, @reqref{CAT-FREQUENCY-001} to @reqref{CAT-FREQUENCY-003}, are in
/// `requirements/frequency.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_FREQUENCY_H
#define CATENAE_FREQUENCY_H

#include <type_traits>

#include "catenae/namespace.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// Whether T is a type a frequency is written in.
    template <typename T>
    inline constexpr bool k_is_frequency_type = std::is_same<T, float>::value || std::is_same<T, double>::value;

    /// A rate in hertz's type.
    template <typename T, typename Rate>
    constexpr T rate_in(Rate rate, std::true_type /*a number*/) noexcept {
        return static_cast<T>(rate);
    }

    /// What is not a number has no value to convert: its call is refused where it is made, and
    /// this stands in so that the refusal prints alone.
    template <typename T, typename Rate>
    constexpr T rate_in(const Rate& /*rate*/, std::false_type /*not a number*/) noexcept {
        return T{1};
    }

} // namespace detail


/// A frequency of `hertz` at a sample rate of `rate` hertz, in cycles per sample: what a design or
/// a spec takes, 1/2 at Nyquist. In `hertz`'s type, `float` or `double`.
template <typename T, typename Rate>
constexpr T cycles_per_sample(T hertz, Rate rate) noexcept {
    static_assert(detail::k_is_frequency_type<T>,
                  "catenae: cycles_per_sample(): hertz is a float or a double, the type of what it returns: "
                  "440.0f or 440.0, not 440");
    static_assert(std::is_arithmetic<Rate>::value,
                  "catenae: cycles_per_sample(): the rate is a number of hertz, of any arithmetic type");
    return hertz / detail::rate_in<T>(rate, std::is_arithmetic<Rate>());
}


/// A frequency of `hertz` at a sample rate of `rate` hertz, as a fraction of Nyquist: what a
/// control of `unit::frequency` takes, 1 at Nyquist. In `hertz`'s type, `float` or `double`.
template <typename T, typename Rate>
constexpr T fraction_of_nyquist(T hertz, Rate rate) noexcept {
    static_assert(detail::k_is_frequency_type<T>,
                  "catenae: fraction_of_nyquist(): hertz is a float or a double, the type of what it returns: "
                  "440.0f or 440.0, not 440");
    static_assert(std::is_arithmetic<Rate>::value,
                  "catenae: fraction_of_nyquist(): the rate is a number of hertz, of any arithmetic type");
    return (hertz + hertz) / detail::rate_in<T>(rate, std::is_arithmetic<Rate>());
}


CATENAE_END_NAMESPACE

#endif // CATENAE_FREQUENCY_H
