/// @file svf_controlled_design.h
/// @brief The design of a state-variable filter whose corner a control sets: an `svf_design`, the
/// range the control is clamped to, the corner a held control rests at and a shelf's factor.
///
/// A controlled design is made by `from_spec(spec, range)` from an `svf_spec`, its `order` among its members,
/// and an `svf_control_range`, both in the designer's type. The spec's design is made as `svf_design` makes
/// it, at the spec's own `frequency`, which is where a control that has not moved rests; its `k`, its
/// mixes and its ramp are what the stage runs, and its `g` is replaced every frame by the fit of the
/// control's value, `g = c R(c^2) / ((1 - c)(1 + c))` for c a fraction of Nyquist. A range of two
/// corners in cycles per sample bounds that control: a member left at 0 is the spec's own frequency,
/// so a range left as an aggregate leaves it is one point, and a stage made so does not move. In
/// `float` and `double` the clamp's words are twice the range's ends; in fixed point a control is a
/// q31 word, the lowest end rounded up, the highest down and the rest corner to the nearest and then
/// into the range, and a range of one point is one word. A shelf's row holds `g` times or over the
/// root of its gain, a factor the design holds, so its range is narrower: `from_spec()` refuses one
/// either of whose ends, times the factor, takes `g` out of the makers' bounds. In fixed point
/// `from_spec()` counts the sums of magnitudes of the states and joints, as `svf_design` counts them at
/// one corner, over the range: at its two ends, two points to the octave down from the upper end,
/// and each corner at which the row's `g` is the tangent of pi p/q, p/q a fraction of the rate with
/// q up to 24, with a point a 64th of an octave either side of each; a range wider than one word
/// is refused where the largest sum raised by a 16th is past a limit. Its numbers are over the range:
/// the latency nominal at the rest corner and its deviation widened to cover the words that run at
/// rest, at the range's two ends, two points to the octave and the corner where the row's `g` is 1, and
/// the tails and the residue the largest there. Those points miss what lies between them, by the
/// limits below. `from_table()` checks a design's words as `from_spec()` would hold them. The fit
/// is anyone's, `svf_fit_g(c)` in `float` and `double`: a tangent with no maths library.
///
/// `from_spec()` over a range runs on the caller's stack and outside the audio path, and the count is
/// most of it. On the Cortex-M33 (`scripts/icount.py`'s key `m33`) its worst call among a low-pass
/// at one and four sections over 0.001 to 0.2, a peak, a bell, a morph and a high shelf is 833,596
/// instructions in float, 24.3 M in double, which that core computes in software, and 1.32 G in
/// q31; one q31 low-pass over 0.01 to 0.4 is 1.69 M at a Q of 0.7071 and 25.9 M at 20, and one
/// over 1e-4 to 0.01 at a Q of 100 is 5.28 G.
///
/// | Contract   |                                                                                     |
/// |------------|-------------------------------------------------------------------------------------|
/// | A design   | `svf_controlled_design<S, Sections>`, made by `from_spec()` or `from_table()` only  |
/// | Range      | `svf_control_range<S>`, cycles per sample, within the designer's bounds; 0: the spec's |
/// | Order      | the spec's: a Butterworth cut of that order at every corner, its type's own numbers |
/// | Control    | a fraction of Nyquist: `S` in `float` and `double`, a q31 word in fixed point       |
/// | Rest       | the spec's `frequency`, where a held control rests before any frame                 |
/// | Shelf      | the row's `g` times or over the root of the gain; the range narrower by it          |
/// | Count      | fixed point: the ends, two to the octave, the fractions to 24ths and their sides    |
/// | Margin     | a range wider than one word refused where its largest sum raised by 1/16 passes     |
/// | Numbers    | the latency at rest, widened over the points; the largest tails and residue there   |
/// | Read at    | `response_at()` and `group_delay_at()`, at a control (`catenae/response.h`)         |
/// | Rejects    | the spec's own; `out_of_range` for a range outside the bounds or not holding it     |
/// | Table      | `from_table(design, lowest, highest, rest, factor, numbers)`; `check::table_rejected` |
/// | Deviation  | a table's: finite, not below 0 by its bits, whatever the thread flushes; -0 as 0    |
/// | Fit        | `svf_fit_g(c)`, public: the row's `g` of a control in `float` and `double`          |
/// | Limits     | a shelf's range; what the points miss; what a ranged `from_spec()` costs            |
///
/// Its requirements, @reqref{CAT-SVF-CONTROLLED-DESIGN-001} to
/// @reqref{CAT-SVF-CONTROLLED-DESIGN-014}, are in `requirements/svf_controlled_design.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_SVF_CONTROLLED_DESIGN_H
#define CATENAE_SVF_CONTROLLED_DESIGN_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "catenae/check.h"
#include "catenae/detail/control_tables.h"
#include "catenae/detail/stated_bound.h"
#include "catenae/detail/svf_kernel.h"
#include "catenae/expected.h"
#include "catenae/log_domain.h"
#include "catenae/namespace.h"
#include "catenae/port.h"
#include "catenae/sample_format.h"
#include "catenae/span.h"
#include "catenae/svf_design.h"
#include "catenae/unit.h"
#include "catenae/with.h"

CATENAE_BEGIN_NAMESPACE


/// Whether an `svf` takes a control, and of what.
enum class svf_control : std::uint8_t {
    none,     ///< the designed filter: its corner is its design's
    frequency ///< its corner a control's, a fraction of Nyquist, every frame
};


/// The corners a control of an `svf`'s corner is clamped to, in cycles per sample, in the type the
/// designer works in. A member left at 0 is the spec's own `frequency`.
template <typename S>
struct svf_control_range {
    using real = detail::svf_real_t<S>; ///< the type the designer works in

    real lowest_frequency;  ///< the lowest corner a control reaches; 0: the spec's own
    real highest_frequency; ///< the highest; 0: the spec's own

    /// A copy with this `lowest_frequency`.
    constexpr svf_control_range with_lowest_frequency(real value) const noexcept {
        return with(*this, &svf_control_range::lowest_frequency, value);
    }

    /// A copy with this `highest_frequency`.
    constexpr svf_control_range with_highest_frequency(real value) const noexcept {
        return with(*this, &svf_control_range::highest_frequency, value);
    }
};


namespace detail {

    /// The value a control of an `svf`'s corner carries in S: S's own in `float` and `double`, a
    /// q31 word in fixed point.
    template <typename S>
    using svf_control_t = storage_t<control_format_t<S, unit::frequency>>;

    /// A shelf's factor in S: S's own word in `float` and `double`, Q2.30 in fixed point.
    template <typename S>
    using svf_factor_t = std::conditional_t<format_traits<S>::is_fixed_point, std::int32_t, storage_t<S>>;

    /// The table of the fit in T, `float` or `double`.
    template <typename T>
    struct svf_fit_table;

    template <>
    struct svf_fit_table<float> {
        static constexpr const std::array<float, 6>& k_quotient = k_tan_quotient_f32;
    };

    template <>
    struct svf_fit_table<double> {
        static constexpr const std::array<double, 11>& k_quotient = k_tan_quotient_f64;
    };

} // namespace detail


/// `g = tan(pi c / 2)` of a fraction of Nyquist c inside the clamp, in `float` or `double`: the fit
/// a controlled filter's row takes, `c R(c^2) / ((1 - c)(1 + c))`, R by Horner, one division and
/// no maths library, in a constant expression too.
template <typename T>
constexpr T svf_fit_g(T c) noexcept {
    static_assert(std::is_same<T, float>::value || std::is_same<T, double>::value,
                  "catenae: svf_fit_g<T> is float's or double's");
    const auto& r   = detail::svf_fit_table<T>::k_quotient;
    const T     u   = c * c;
    T           acc = r[r.size() - 1];
    for (std::size_t i = r.size() - 1; i-- > 0;) {
        acc = r[i] + acc * u;
    }
    return (c * acc) / ((T{1} - c) * (T{1} + c));
}


namespace detail {

    /// The fit in integers: `g` in Q5.26 of c in q31, between 2^15 and the clamp's highest word.
    /// u = c^2 floored to Q0.32, R by Horner in Q2.30 with each product floored, c R floored by
    /// three bits, and one division of 64 bits by 2^32 - u, its quotient rounded to the nearest.
    constexpr std::int32_t svf_fit_g_q26(std::int32_t c) noexcept {
        const auto          wide = static_cast<std::uint64_t>(c);
        const auto          u    = static_cast<std::uint32_t>((wide * wide) >> 30u);
        const std::int32_t  r    = horner_q2_30(k_tan_quotient_q30, static_cast<std::int64_t>(u));
        const std::uint64_t n    = (wide * static_cast<std::uint64_t>(r)) >> 3u;
        const std::uint32_t d    = 0u - u; // 2^32 - u
        return static_cast<std::int32_t>((n + (d >> 1u)) / d);
    }

    /// A Q5.26 `g` times a Q2.30 factor, rounded half up.
    constexpr std::int32_t svf_times_factor(std::int32_t g, std::int32_t factor) noexcept {
        return static_cast<std::int32_t>(
            shift_right(static_cast<std::int64_t>(g) * factor + std::int64_t{0x20000000}, 30)); // half of 2^30
    }

    /// The lowest q31 word the fit takes: below it the divisor's word would be 0.
    inline constexpr std::int32_t k_svf_least_control = 32768;

    /// What a controlled design's maker is asked beside the spec: the range's ends and a shelf's
    /// factor, in the type it works in.
    template <typename R>
    struct svf_range_request {
        R lowest;  ///< the lowest corner, cycles per sample
        R highest; ///< the highest
        R factor;  ///< a shelf's: the row's `g` over its corner's; 1 for every other response
    };

    // The compiled designer (src/svf_design.cpp), in float and in double, each in its own type.

    /// A shelf's factor for `request`, as the designer makes the row's `g` of its corner's: the root
    /// of the gain for a high shelf, its reciprocal for a low one, 1 for every other response.
    float  svf_shelf_factor(const svf_request<float>& request) noexcept;
    double svf_shelf_factor(const svf_request<double>& request) noexcept;

    /// A controlled design's numbers over `range`: the design at `request`'s frequency, and at the
    /// range's ends, two points to the octave and the corner where the row's `g` is 1; or
    /// `out_of_range` where an end's `g`, by the fit, times the factor is outside the makers' bounds.
    expected<svf_numbers, status> svf_controlled_numbers(const svf_request<float>&       request,
                                                         const svf_range_request<float>& range,
                                                         std::size_t                     sections) noexcept;
    expected<svf_numbers, status> svf_controlled_numbers(const svf_request<double>&       request,
                                                         const svf_range_request<double>& range,
                                                         std::size_t                      sections) noexcept;

    /// The control's words of a fixed-point range: the lowest, the highest and the rest's.
    struct svf_control_words {
        std::int32_t lowest;  ///< the clamp's lowest word
        std::int32_t highest; ///< its highest
        std::int32_t rest;    ///< where a held control rests
    };

    /// A fixed-point controlled design's numbers over its control's words: the sums counted at the
    /// count's points against the format's limits, a range wider than one word by a margin of a 16th,
    /// and the numbers over the report's points; or the status. `rows` are the design's at rest.
    expected<svf_numbers, status> svf_controlled_fixed(const svf_request<float>&         request,
                                                       const svf_fixed_format&           format,
                                                       span<const svf_row<std::int32_t>> rows,
                                                       const svf_control_words& words, std::int32_t factor) noexcept;

    /// The q31 words of a fixed-point range, from its corners in cycles per sample: one point the
    /// nearest word to twice it; else the lowest rounded up and the highest down; the rest the
    /// nearest, clamped into them.
    svf_control_words svf_control_words_of(float lowest, float highest, float rest) noexcept;

    /// Whether a stored control value is a number inside a format's bounds.
    template <typename T>
    constexpr bool svf_control_in_bounds(T c, T lowest, T highest) noexcept {
        return c >= lowest && c <= highest;
    }

} // namespace detail


/// The design of an `svf<S, Ch, Sections, svf_control::frequency>`: an `svf_design` at the rest
/// corner, the range a control is clamped to, the rest corner's control and a shelf's factor, with
/// the numbers its stage reports over the range. A class, not an aggregate: only `from_spec()` and
/// `from_table()` produce one.
template <typename S, std::size_t Sections = 1>
class svf_controlled_design {
  public:
    using inner_type                      = svf_design<S, Sections>;  ///< the design at rest
    using real                            = detail::svf_real_t<S>;    ///< what its designer works in
    using control_type                    = detail::svf_control_t<S>; ///< a control's value
    using factor_type                     = detail::svf_factor_t<S>;  ///< a shelf's factor
    static constexpr std::size_t sections = Sections;                 ///< how many

    /// The design `spec` asks for, over `range`, or the card's status. Outside the audio path.
    static expected<svf_controlled_design, status> from_spec(const svf_spec<S>&          spec,
                                                             const svf_control_range<S>& range) noexcept {
        const expected<inner_type, status> inner = inner_type::from_spec(spec);
        if (!inner) {
            return unexpected(inner.error());
        }
        if (!detail::svf_finite(range.lowest_frequency) || !detail::svf_finite(range.highest_frequency)) {
            return unexpected(status::invalid_argument);
        }
        const real lowest  = or_spec(range.lowest_frequency, spec.frequency);
        const real highest = or_spec(range.highest_frequency, spec.frequency);
        if (!(lowest >= svf_min_frequency<S> && highest <= svf_max_frequency<S> && lowest <= spec.frequency
              && spec.frequency <= highest)) {
            return unexpected(status::out_of_range);
        }
        const detail::svf_request<real> request = {
            spec.response,          spec.frequency,          spec.q,
            spec.resonance,         spec.position,           spec.gain_db,
            spec.ramp_frames,       svf_min_frequency<S>,    svf_max_frequency<S>,
            detail::k_svf_g_low<S>, detail::k_svf_g_high<S>, spec.order};
        const real factor = detail::svf_shelf_factor(request);
        if constexpr (k_fixed) {
            const detail::svf_control_words     words   = detail::svf_control_words_of(lowest, highest, spec.frequency);
            const auto                          q30     = static_cast<std::int32_t>(factor * 1073741824.0f + 0.5f);
            const expected<svf_numbers, status> numbers = detail::svf_controlled_fixed(
                request, detail::k_svf_format<S>, span<const row_type>(inner->rows()), words, q30);
            if (!numbers) {
                return unexpected(numbers.error());
            }
            return svf_controlled_design(*inner, words.lowest, words.highest, words.rest, q30, *numbers);
        }
        else {
            const expected<svf_numbers, status> numbers = detail::svf_controlled_numbers(
                request, detail::svf_range_request<real>{lowest, highest, factor}, Sections);
            if (!numbers) {
                return unexpected(numbers.error());
            }
            return svf_controlled_design(*inner, lowest + lowest, highest + highest, spec.frequency + spec.frequency,
                                         factor, *numbers);
        }
    }

    /// A design from an `svf_design`, the clamp's two control values, the rest's, a shelf's factor
    /// and the numbers over the range, checked: the values numbers with the lowest above 0, the rest
    /// between the two ends and the highest below Nyquist (in fixed point, at least the fit's least
    /// word and at most the highest a `from_spec()` gives), the factor positive and finite, the numbers
    /// finite and the latency's deviation not below 0. A table that fails does not initialise a
    /// constant; at run time it reaches the handler. The numbers are its author's, the deviation
    /// read by its bits whatever the thread's flush-to-zero setting (a subnormal one below 0 refused,
    /// -0 stated as 0), and a fixed-point table's sums are not counted.
    static constexpr svf_controlled_design from_table(const inner_type& inner, control_type lowest,
                                                      control_type highest, control_type rest, factor_type factor,
                                                      const svf_numbers& numbers) noexcept {
        bool ok = detail::svf_finite_number(numbers.nominal_latency)
                  && detail::stated_bound_ok(numbers.latency_deviation)
                  && detail::svf_finite_number(numbers.flush_residue);
        if constexpr (k_fixed) {
            ok = ok && lowest >= detail::k_svf_least_control && lowest <= rest && rest <= highest
                 && highest <= k_fixed_highest && factor > 0;
        }
        else {
            ok = ok && detail::svf_finite(lowest) && detail::svf_finite(highest) && detail::svf_finite(rest)
                 && detail::svf_finite(factor) && lowest > control_type{0} && lowest <= rest && rest <= highest
                 && highest < control_type{1} && factor > control_type{0};
        }
        check_always(ok, check::table_rejected);
        return svf_controlled_design(inner, lowest, highest, rest, factor, numbers, detail::from_a_table{});
    }

    /// The design at rest: `k`, the mixes and the ramp the stage runs; its `g` is not read.
    constexpr const inner_type& design() const noexcept {
        return m_inner;
    }

    /// The clamp's lowest control value.
    constexpr control_type lowest() const noexcept {
        return m_lowest;
    }

    /// The clamp's highest control value.
    constexpr control_type highest() const noexcept {
        return m_highest;
    }

    /// Where a held control rests before any frame.
    constexpr control_type rest() const noexcept {
        return m_rest;
    }

    /// A shelf's factor: the row's `g` over the fit's; 1 for every other response.
    constexpr factor_type factor() const noexcept {
        return m_factor;
    }

    /// The numbers over the range.
    constexpr const svf_numbers& numbers() const noexcept {
        return m_numbers;
    }

    /// The frames a stage takes to reach this design from another; 0 jumps.
    constexpr std::uint32_t ramp_frames() const noexcept {
        return m_inner.ramp_frames();
    }

    /// A copy with this ramp, at most 2^24 frames: a longer one reaches the handler.
    constexpr svf_controlled_design with_ramp_frames(std::uint32_t value) const noexcept {
        return svf_controlled_design(m_inner.with_ramp_frames(value), m_lowest, m_highest, m_rest, m_factor, m_numbers);
    }

    /// `{nominal, deviation}` over the range, in frames.
    constexpr stage_latency latency() const noexcept {
        return {m_numbers.nominal_latency, m_numbers.latency_deviation};
    }

    /// The exact tail over the range, in frames.
    constexpr std::size_t tail_frames() const noexcept {
        return m_numbers.tail_frames;
    }

    /// The practical tail over the range, in frames.
    constexpr std::size_t practical_tail_frames() const noexcept {
        return m_numbers.practical_tail_frames;
    }

    /// The residue bound after the exact tail, over the range.
    constexpr float flush_residue() const noexcept {
        return m_numbers.flush_residue;
    }

  private:
    using row_type = typename inner_type::row_type;

    /// A range's member, or the spec's own corner where it is 0 (compared without `==`).
    static constexpr real or_spec(real member, real frequency) noexcept {
        return member < real{0} || member > real{0} ? member : frequency;
    }
    static constexpr bool k_fixed = format_traits<S>::is_fixed_point;

    /// The highest word a fixed-point `from_spec()` gives: twice the format's highest corner, rounded
    /// down, a q31 word.
    static constexpr std::int32_t k_fixed_highest = 2104534016;

    constexpr svf_controlled_design(const inner_type& inner, control_type lowest, control_type highest,
                                    control_type rest, factor_type factor, const svf_numbers& numbers) noexcept
    : m_inner(inner)
    , m_lowest(lowest)
    , m_highest(highest)
    , m_rest(rest)
    , m_factor(factor)
    , m_numbers(numbers) {}

    /// A table's design: the same, the deviation stated by `stated_bound()` where it stands.
    constexpr svf_controlled_design(const inner_type& inner, control_type lowest, control_type highest,
                                    control_type rest, factor_type factor, const svf_numbers& numbers,
                                    detail::from_a_table) noexcept
    : svf_controlled_design(inner, lowest, highest, rest, factor, numbers) {
        detail::state_deviation(m_numbers);
    }

    inner_type   m_inner;
    control_type m_lowest;
    control_type m_highest;
    control_type m_rest;
    factor_type  m_factor;
    svf_numbers  m_numbers;
};


CATENAE_END_NAMESPACE

#endif // CATENAE_SVF_CONTROLLED_DESIGN_H
