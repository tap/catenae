/// @file response.h
/// @brief What a design does at a frequency, read from the words it holds: its response and its
/// group delay, and two responses in series.
///
/// `response_at(design, f)` is the complex response of a filter's design at f cycles per sample,
/// and `group_delay_at(design, f)` its group delay there in frames, each in the type of the
/// frequency, `float` or `double`. Both are constant expressions, call no maths library and check
/// nothing, so a page that draws a curve, a test or a `static_assert` reads a design by one call a
/// point. They read for a program's own use, outside the audio path.
///
/// A reading is the response of the words the design holds, taken as exact numbers. It is not the
/// curve the spec asks for: the words are rounded to the format, and in `float` a `biquad` at a low
/// corner is another filter than the one asked for. And it is not the stage's output: the stage
/// rounds every product it makes. A `float` peaking `biquad` of +12 dB and Q 10 at 20 Hz of 192 kHz
/// reads 4.22 dB at its centre, where its stage's response to an impulse of 1 is 9.56 dB and to one
/// of 0.001 is 5.42 dB (@reqref{CAT-BIQUAD-DESIGN-011}). A design's stated latency is a reading: its
/// nominal is `group_delay_at()` at the reference its designer names, in `double` for a biquad and
/// in the designer's own type for a state-variable filter, bit for bit.
///
/// A biquad's and a state-variable section's words are read as a ratio of quadratics in the
/// bilinear variable, each sum compensated, so a frequency near DC or Nyquist keeps its digits. An
/// FIR's are summed by Horner's rule; taps that mirror each other bit for bit have the delay of their
/// centre at every frequency, and any other's delay is the sum of n h[n] z^-n over that of h[n] z^-n.
/// Decibels are the caller's line: 20 log10 of the magnitude, with a floor for a zero, and in
/// `float` of the magnitude and not of its square, which leaves the type's range at -380 dB.
///
/// One point costs, on a Cortex-M4F at -O3, 154 instructions for a `float` biquad section's response
/// and 181 for its delay, 172 and 187 for a `float` state-variable section's, 236 for a q31 one's
/// response, and 581 and 3,034 for an FIR of 63 taps that do not mirror, the loop's own among them
/// (the ratchet's `response_*` and `group_delay_*`). A `float` reading of a `float` or a fixed-point
/// design links no software double; a reading of a `double` design, in either type, does where
/// `double` is software.
///
/// | Contract   |                                                                                       |
/// |------------|---------------------------------------------------------------------------------------|
/// | Reads      | `biquad_design` (a Butterworth's, the K-weighting's), `svf_design`, `gain_design`,    |
/// |            | `ramped_biquad_design` (the filter it goes to), `fir_design`                          |
/// | Controlled | `svf_controlled_design`, at a control: `response_at(design, at_control(c), f)`        |
/// | FFT FIR    | `catenae/fft_fir_response.h`, apart, since it holds a transform                       |
/// | Refused    | a stage, a chain, any other design, by a message                                      |
/// | Frequency  | cycles per sample, in `float` or `double`; any finite one, folded onto 0 to 1/2       |
/// | Not finite | a response and a delay that are not numbers; no check                                 |
/// | On a zero  | the response 0, the delay its limit; beside a zero, the delay the words have          |
/// | Gain       | its level at every frequency, and no delay                                            |
/// | In series  | `in_series(first, second)`: the product; the delays add                               |
/// | Limits     | `float` at a high Q; beside a zero; an FIR's delay in `float`; what a reading leaves out |
///
/// Its requirements, @reqref{CAT-RESPONSE-001} to @reqref{CAT-RESPONSE-021}, are in
/// `requirements/response.sdoc`, its limits from @reqref{CAT-RESPONSE-017}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_RESPONSE_H
#define CATENAE_RESPONSE_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>

#include "catenae/biquad_design.h"
#include "catenae/detail/response_kernel.h"
#include "catenae/fir_design.h"
#include "catenae/gain.h"
#include "catenae/namespace.h"
#include "catenae/ramped_biquad.h"
#include "catenae/sample_format.h"
#include "catenae/sample_traits.h"
#include "catenae/stage_traits.h"
#include "catenae/svf_controlled_design.h"
#include "catenae/svf_design.h"

CATENAE_BEGIN_NAMESPACE


/// A control's value where a controlled design is read, as `at_control()` gives it: a type of its
/// own, so that it is never taken for the frequency beside it.
template <typename T>
struct held_control {
    T value; ///< in the design's `control_type`
};


/// `value` as the control a controlled design is read at: a fraction of Nyquist, in the design's
/// `control_type`, held there. The reading clamps it to the design's range as the stage does.
template <typename T>
constexpr held_control<T> at_control(T value) noexcept {
    return {value};
}


/// Two responses one after the other, as two stages of a chain are: their product.
template <typename R>
constexpr complex<R> in_series(complex<R> first, complex<R> second) noexcept {
    return {first.re * second.re - first.im * second.im, first.re * second.im + first.im * second.re};
}


namespace detail {

    /// Whether a frequency is finite (false for a NaN).
    template <typename R>
    constexpr bool response_is_finite(R f) noexcept {
        return detail::response_magnitude(f) <= std::numeric_limits<R>::max();
    }

    /// A section's response at a point: its numerator over its denominator.
    template <typename R>
    constexpr complex<R> section_response(const s_section<R>& s, const response_terms<R>& at) noexcept {
        const quadratic_reading<R> n  = detail::quadratic_read(s.n, at);
        const quadratic_reading<R> d  = detail::quadratic_read(s.d, at);
        const R                    nr = n.low - n.high;
        const R                    dr = d.low - d.high;
        return {(nr * dr + n.im * d.im) / d.mag, (n.im * dr - nr * d.im) / d.mag};
    }

    /// A cascade's response at the point: its sections' in series, in the order they run.
    template <typename R, std::size_t Sections>
    constexpr complex<R> sections_response(const std::array<s_section<R>, Sections>& sections,
                                           const response_terms<R>&                  at) noexcept {
        complex<R> h = detail::section_response(sections[0], at);
        for (std::size_t i = 1; i < Sections; ++i) {
            h = catenae::in_series(h, detail::section_response(sections[i], at));
        }
        return h;
    }

    /// z^-1 at a point, (1 - s) / (1 + s) at s = j p / q.
    template <typename R>
    constexpr complex<R> response_back(response_point<R> at) noexcept {
        const R all = at.q * at.q + at.p * at.p;
        return {(at.q - at.p) * (at.q + at.p) / all, -(R{2} * at.p * at.q) / all};
    }

    /// An FIR's sum over its taps at a point, by Horner's rule, in the taps' own units.
    template <typename R, typename C>
    constexpr complex<R> fir_sum(const C* taps, std::size_t count, response_point<R> at) noexcept {
        const complex<R> back = detail::response_back(at);
        complex<R>       h    = {R{0}, R{0}};
        for (std::size_t i = count; i-- > 0;) {
            h = catenae::in_series(h, back);
            h.re += static_cast<R>(taps[i]);
        }
        return h;
    }

    /// The delay of taps that do not mirror, as its difference from the centre's: with n counted
    /// from the centre and S_m the sum of n^m h[n] z^-n, Re(S_1 / S_0). Where S_0 is 0 it is the
    /// limit, Re(S_(m+1) / ((m + 1) S_m)) for the first m whose sum is not. A sum is 0 when it is at
    /// most 8 of R's epsilon times what its own rounding and z^-1's can be: the sizes of Horner's
    /// partial sums, added, and of the next sum, by which z^-1's own rounding moves it.
    template <typename R, typename C>
    constexpr R fir_delay_from_centre(const C* taps, std::size_t count, response_point<R> at) noexcept {
        constexpr unsigned most   = 3; // a zero of higher multiplicity reads as the centre
        const complex<R>   back   = detail::response_back(at);
        const R            centre = static_cast<R>(count - 1) * static_cast<R>(0.5);
        for (unsigned m = 0; m <= most; ++m) {
            complex<R> low   = {R{0}, R{0}};
            complex<R> high  = {R{0}, R{0}};
            R          sizes = R{0};
            for (std::size_t i = count; i-- > 0;) {
                const R n = static_cast<R>(i) - centre;
                R       w = static_cast<R>(taps[i]);
                for (unsigned j = 0; j < m; ++j) {
                    w *= n;
                }
                low  = catenae::in_series(low, back);
                high = catenae::in_series(high, back);
                low.re += w;
                high.re += w * n;
                sizes += detail::response_magnitude(low.re) + detail::response_magnitude(low.im);
            }
            const R size = detail::response_magnitude(low.re) + detail::response_magnitude(low.im);
            const R next = detail::response_magnitude(high.re) + detail::response_magnitude(high.im);
            if (size > static_cast<R>(8) * std::numeric_limits<R>::epsilon() * (sizes + next)) {
                const R x = low.re / size;
                const R y = low.im / size;
                return (high.re / size * x + high.im / size * y) / ((x * x + y * y) * static_cast<R>(m + 1));
            }
        }
        return R{0};
    }

    /// How a design is read, for each design that is: `response<R>(design, f)` and `delay<R>(design, f)`
    /// at a finite f in cycles per sample, or for a controlled design's the same with a control.
    template <typename Design>
    struct response_reader {
        static constexpr bool k_reads   = false; ///< whether its response is read
        static constexpr bool k_delays  = false; ///< whether its group delay is too
        static constexpr bool k_control = false; ///< whether it is read at a control
    };

    /// What a design that is read by its own words says.
    struct response_reader_plain {
        static constexpr bool k_reads   = true;
        static constexpr bool k_delays  = true;
        static constexpr bool k_control = false;
    };

    template <typename S, std::size_t Sections>
    struct response_reader<biquad_design<S, Sections>> : response_reader_plain {
        using design_type = biquad_design<S, Sections>;

        /// The held rows as a reader in R has them.
        template <typename R>
        static constexpr std::array<s_section<R>, Sections> held(const design_type& design) noexcept {
            std::array<s_section<R>, Sections> out{};
            for (std::size_t i = 0; i < Sections; ++i) {
                out[i] = detail::section_of<R, typename design_type::coefficient_type>(design.table()[i]);
            }
            return out;
        }

        template <typename R>
        static constexpr complex<R> response(const design_type& design, R f) noexcept {
            const complex<R> h =
                detail::sections_response(held<R>(design), detail::response_terms_of(detail::response_point_of(f)));
            const R shift = static_cast<R>(std::uint32_t{1} << static_cast<unsigned>(design.gain_shift()));
            return {h.re * shift, h.im * shift};
        }

        template <typename R>
        static constexpr R delay(const design_type& design, R f) noexcept {
            const std::array<s_section<R>, Sections> sections = held<R>(design);
            return detail::sections_delay(sections.data(), Sections,
                                          detail::response_terms_of(detail::response_point_of(f)));
        }
    };

    template <typename S, std::size_t Sections>
    struct response_reader<svf_design<S, Sections>> : response_reader_plain {
        using design_type = svf_design<S, Sections>;

        /// The held rows and their derived words as a reader in R has them.
        template <typename R>
        static constexpr std::array<s_section<R>, Sections> held(const design_type& design) noexcept {
            std::array<s_section<R>, Sections> out{};
            for (std::size_t i = 0; i < Sections; ++i) {
                out[i] = detail::section_of_svf<R>(design.rows()[i], design.derived()[i]);
            }
            return out;
        }

        template <typename R>
        static constexpr complex<R> response(const design_type& design, R f) noexcept {
            return detail::sections_response(held<R>(design), detail::response_terms_of(detail::response_point_of(f)));
        }

        template <typename R>
        static constexpr R delay(const design_type& design, R f) noexcept {
            const std::array<s_section<R>, Sections> sections = held<R>(design);
            return detail::sections_delay(sections.data(), Sections,
                                          detail::response_terms_of(detail::response_point_of(f)));
        }
    };

    /// A controlled filter's: its rows with the `g` a frame at the control makes of them, and the
    /// pair that `g` derives.
    template <typename S, std::size_t Sections>
    struct response_reader<svf_controlled_design<S, Sections>> {
        using design_type  = svf_controlled_design<S, Sections>;
        using control_type = typename design_type::control_type;

        static constexpr bool k_reads   = true;
        static constexpr bool k_delays  = true;
        static constexpr bool k_control = true;

        /// The sections at a control, clamped as the stage clamps it: one that is not a number is
        /// the range's lowest end.
        template <typename R>
        static constexpr std::array<s_section<R>, Sections> held(const design_type& design,
                                                                 control_type       control) noexcept {
            control_type c = design.lowest();
            if (control >= design.lowest()) {
                c = control <= design.highest() ? control : design.highest();
            }
            std::array<s_section<R>, Sections> out{};
            for (std::size_t i = 0; i < Sections; ++i) {
                auto row = design.design().rows()[i];
                if constexpr (format_traits<S>::is_fixed_point) {
                    row[0] = detail::svf_times_factor(detail::svf_fit_g_q26(c), design.factor());
                }
                else {
                    row[0] = catenae::svf_fit_g(c) * design.factor();
                }
                out[i] = detail::section_of_svf<R>(row, detail::svf_derived(row[0], row[1]));
            }
            return out;
        }

        template <typename R>
        static constexpr complex<R> response(const design_type& design, control_type control, R f) noexcept {
            return detail::sections_response(held<R>(design, control),
                                             detail::response_terms_of(detail::response_point_of(f)));
        }

        template <typename R>
        static constexpr R delay(const design_type& design, control_type control, R f) noexcept {
            const std::array<s_section<R>, Sections> sections = held<R>(design, control);
            return detail::sections_delay(sections.data(), Sections,
                                          detail::response_terms_of(detail::response_point_of(f)));
        }
    };

    /// A ramped filter's: the filter it goes to.
    template <typename S, std::size_t Sections>
    struct response_reader<ramped_biquad_design<S, Sections>> : response_reader_plain {
        using goal = response_reader<biquad_design<S, Sections>>;

        template <typename R>
        static constexpr complex<R> response(const ramped_biquad_design<S, Sections>& design, R f) noexcept {
            return goal::template response<R>(design.filter, f);
        }

        template <typename R>
        static constexpr R delay(const ramped_biquad_design<S, Sections>& design, R f) noexcept {
            return goal::template delay<R>(design.filter, f);
        }
    };

    /// A gain's: its level, a Q4.27 word in fixed point.
    template <typename S>
    struct response_reader<gain_design<S>> : response_reader_plain {
        template <typename R>
        static constexpr complex<R> response(const gain_design<S>& design, R) noexcept {
            constexpr R unit = format_traits<S>::is_fixed_point ? static_cast<R>(7.450580596923828125e-9) : R{1};
            return {static_cast<R>(design.level) * unit, R{0}}; // 2^-27
        }

        template <typename R>
        static constexpr R delay(const gain_design<S>&, R) noexcept {
            return R{0};
        }
    };

    template <typename S, std::size_t Taps, fir_phase Phase>
    struct response_reader<fir_design<S, Taps, Phase>> : response_reader_plain {
        using design_type = fir_design<S, Taps, Phase>;
        using tap_type    = typename design_type::coefficient_type;

        template <typename R>
        static constexpr complex<R> response(const design_type& design, R f) noexcept {
            constexpr R      unit = static_cast<R>(1.0 / sample_traits<storage_t<S>>::coeff_scale);
            const complex<R> h    = detail::fir_sum(design.data(), Taps, detail::response_point_of(f));
            return {h.re * unit, h.im * unit};
        }

        /// Taps that mirror have the centre's delay at every frequency, zeros among them: the
        /// terms of S_1 about the centre cancel in pairs.
        template <typename R>
        static constexpr R delay(const design_type& design, R f) noexcept {
            constexpr R centre = static_cast<R>(Taps - 1) * static_cast<R>(0.5);
            if (detail::fir_table_ok<tap_type, Taps>(design.data(), true)) {
                return centre;
            }
            return centre + detail::fir_delay_from_centre(design.data(), Taps, detail::response_point_of(f));
        }
    };

    /// The type a reading of a frequency in F is made in: F, or `float` where F is refused.
    template <typename F>
    using reading_t = std::conditional_t<std::is_same<F, double>::value, double, float>;

    /// What a control is read from.
    template <typename Control>
    struct response_control {
        static constexpr bool k_given = false;
        using value_type              = void;
    };

    template <typename T>
    struct response_control<held_control<T>> {
        static constexpr bool k_given = true;
        using value_type              = T;
    };

    /// Whether a design is read at a frequency in F, each refusal saying why, alone.
    template <typename Design, typename F, bool Delay, bool AtControl>
    constexpr bool response_accepts() noexcept {
        using reader               = response_reader<Design>;
        constexpr bool frequency   = std::is_same<F, float>::value || std::is_same<F, double>::value;
        constexpr bool a_chain     = is_chain<Design>::value;
        constexpr bool a_stage     = is_stage<Design>::value && !a_chain;
        constexpr bool other       = !reader::k_reads && !a_stage && !a_chain;
        constexpr bool no_control  = reader::k_control && !AtControl;
        constexpr bool not_control = reader::k_reads && !reader::k_control && AtControl;
        constexpr bool no_delay    = reader::k_reads && Delay && !reader::k_delays;
        static_assert(frequency, "catenae: a design is read at a frequency in cycles per sample, a float or a double, "
                                 "the last argument");
        static_assert(
            !frequency || !a_chain,
            "catenae: a chain has no design to read: read each stage's, by catenae::stage<I>(chain).design(), "
            "and multiply the responses by in_series(), the delays adding");
        static_assert(!frequency || !a_stage,
                      "catenae: a response is read from a design and this is a stage: give its design()");
        static_assert(!frequency || !other,
                      "catenae: no response is read from this type: response_at() and group_delay_at() read a biquad's "
                      "design, a state-variable filter's, a ramped biquad's, a gain's and an FIR's, and "
                      "catenae/fft_fir_response.h's response_at() an FFT FIR's");
        static_assert(!frequency || !no_control,
                      "catenae: a controlled filter's design is read at a control: give at_control(c) before the "
                      "frequency, c a fraction of Nyquist in the design's control_type");
        static_assert(!frequency || !not_control,
                      "catenae: only a controlled filter's design is read at a control: give this one the frequency "
                      "alone");
        static_assert(!frequency || !no_delay, "catenae: an FFT FIR's group delay is not read: read the design of the "
                                               "taps it was made from, or the latency it states");
        return frequency && !a_chain && !a_stage && !other && !no_control && !not_control && !no_delay;
    }

    /// Whether a control is given as a controlled design takes it.
    template <typename Design, typename Control>
    constexpr bool response_control_fits() noexcept {
        using given            = response_control<Control>;
        using wanted           = typename Design::control_type;
        constexpr bool a_value = std::is_same<typename given::value_type, wanted>::value;
        static_assert(given::k_given, "catenae: a control is given as at_control(c), so that it is not taken for the "
                                      "frequency beside it");
        static_assert(!given::k_given || a_value,
                      "catenae: at_control() takes a value of the design's control_type: float or double as the "
                      "filter's format is, and a q31 word in a std::int32_t for a fixed-point one");
        return given::k_given && a_value;
    }

    /// A response and a delay that are not numbers.
    template <typename R>
    inline constexpr R k_not_read = std::numeric_limits<R>::quiet_NaN();

} // namespace detail


/// The response of `design` at `frequency` in cycles per sample, H(e^(j 2 pi f)), in the frequency's
/// type: what a tone there is multiplied by, magnitude and phase. Not a number where the frequency is not.
template <typename Design, typename F>
constexpr complex<detail::reading_t<F>> response_at(const Design& design, F frequency) noexcept {
    using real = detail::reading_t<F>;
    if constexpr (detail::response_accepts<Design, F, false, false>()) {
        if (detail::response_is_finite(frequency)) {
            return detail::response_reader<Design>::template response<real>(design, frequency);
        }
    }
    else {
        static_cast<void>(design);
        static_cast<void>(frequency);
    }
    return {detail::k_not_read<real>, detail::k_not_read<real>};
}


/// The response of a controlled filter's `design` with its control held at `control`, which is
/// `at_control(c)`.
template <typename Design, typename Control, typename F>
constexpr complex<detail::reading_t<F>> response_at(const Design& design, Control control, F frequency) noexcept {
    using real = detail::reading_t<F>;
    if constexpr (detail::response_accepts<Design, F, false, true>()) {
        if constexpr (detail::response_control_fits<Design, Control>()) {
            if (detail::response_is_finite(frequency)) {
                return detail::response_reader<Design>::template response<real>(design, control.value, frequency);
            }
        }
    }
    static_cast<void>(design);
    static_cast<void>(control);
    static_cast<void>(frequency);
    return {detail::k_not_read<real>, detail::k_not_read<real>};
}


/// The group delay of `design` at `frequency` in cycles per sample, in frames, in the frequency's
/// type. It can be negative. Not a number where the frequency is not.
template <typename Design, typename F>
constexpr detail::reading_t<F> group_delay_at(const Design& design, F frequency) noexcept {
    using real = detail::reading_t<F>;
    if constexpr (detail::response_accepts<Design, F, true, false>()) {
        if (detail::response_is_finite(frequency)) {
            return detail::response_reader<Design>::template delay<real>(design, frequency);
        }
    }
    else {
        static_cast<void>(design);
        static_cast<void>(frequency);
    }
    return detail::k_not_read<real>;
}


/// The group delay of a controlled filter's `design` with its control held at `control`, which is
/// `at_control(c)`.
template <typename Design, typename Control, typename F>
constexpr detail::reading_t<F> group_delay_at(const Design& design, Control control, F frequency) noexcept {
    using real = detail::reading_t<F>;
    if constexpr (detail::response_accepts<Design, F, true, true>()) {
        if constexpr (detail::response_control_fits<Design, Control>()) {
            if (detail::response_is_finite(frequency)) {
                return detail::response_reader<Design>::template delay<real>(design, control.value, frequency);
            }
        }
    }
    static_cast<void>(design);
    static_cast<void>(control);
    static_cast<void>(frequency);
    return detail::k_not_read<real>;
}


CATENAE_END_NAMESPACE

#endif // CATENAE_RESPONSE_H
