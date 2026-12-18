/// @file dynamics_design.h
/// @brief Dynamics designs: a compressor's, a look-ahead limiter's and an expander's numbers, made from a spec.
///
/// Each design holds the numbers its stage runs, in S, made only by `from_spec()` from a spec in dB and
/// frames, or by `from_table()` from numbers it checks. Levels are in nepers, the natural logarithm
/// of an amplitude, dB x ln 10 / 20 (1 Np is 8.686 dB), so the per-frame path takes one `log` and
/// one `exp` in S. A time is a time constant tau >= 0, in frames: a one-pole of coefficient
/// exp(-1 / tau) and complement -expm1(-1 / tau), both made in double; tau = 0 is instant. A
/// compressor's spec is a threshold T, a ratio R from 1 to infinity, a knee W >= 0 (dB), attack and
/// release time constants and a make-up gain M (dB), for the gain computer and smooth decoupled
/// peak detector of Giannoulis, Massberg and Reiss, "Digital Dynamic Range Compressor Design: A
/// Tutorial and Analysis", JAES 60(6), 2012. A limiter's is a threshold T (dB), the ceiling no
/// sample exceeds, and a release; its look-ahead is its stage's type. A compressor's knee begins,
/// and a limiter's threshold lies, at -192 dB or above, so that silence, whose level is 2^-32
/// (-192.66 dB), is never reduced. An expander's is a threshold
/// T, a ratio R from 1 to infinity (infinity: a gate), a knee W, a range (the most it cuts, dB,
/// above 0), an attack, a hold (whole frames) and a release, for the downward expander and gate of
/// Reiss and McPherson, "Audio Effects: Theory, Implementation and Application", CRC Press, 2014,
/// ch. 6.
///
/// `from_spec()` runs on the caller's stack, outside the audio path: a few `exp` and `expm1` in double.
/// On the Cortex-M33 its worst call (Bench run 46001165800) is the compressor's 11,225
/// instructions, the limiter's 6,617 and the expander's 11,262, with 452, 300 and 476 B of stack;
/// in q31 (Bench run 46196851470), 14,103, 12,204 and 14,193 instructions, with 484, 380 and 508 B.
///
/// In q15, q31 and Q4.27 the numbers are int32s: levels, knees and make-up in bits as Q7.24 (the
/// integer log domain, `log_domain.h`), the compressor's slope 1 - 1/R in Q1.30, the
/// expander's R - 1 in Q16.16 (32,768 or more, or an infinite ratio, a gate), each knee's 1 / (2W)
/// as a 31-bit mantissa and a shift, each time constant's coefficient in Q0.31 with its complement
/// 2^31 less it, and the limiter's ceiling in the sample's own units, rounded down. Levels are read
/// against full scale, 1.0, in every format.
///
/// | Contract    |                                                                                                  |
/// |-------------|--------------------------------------------------------------------------------------------------|
/// | Designs     | `compressor_design<S>`, `limiter_design<S>`, `expander_design<S>`: `from_spec()`, `from_table()` |
/// | Levels      | nepers: dB x ln 10 / 20                                                                          |
/// | Compressor  | T, R from 1 to infinity, knee W >= 0, attack, release, make-up M                                 |
/// | Limiter     | T, the ceiling, a release; the look-ahead is the stage's type                                    |
/// | Expander    | T, R from 1 to infinity (infinity a gate), knee W, range above 0, attack, hold, release          |
/// | Times       | frames, as a time constant tau >= 0: a one-pole of coefficient exp(-1 / tau); 0 is instant       |
/// | Rejects     | with `status::invalid_argument` or `status::out_of_range`, as its requirements name              |
/// | Table       | `from_table()` checks ranges and finiteness in S: no constant, or `check::table_rejected`        |
/// | Cost        | `from_spec()`: a few `exp` and `expm1` in double, on the caller's stack, outside the audio path  |
/// | Fixed point | int32s: levels in bits as Q7.24, slopes in Q1.30 and Q16.16, coefficients in Q0.31               |
/// | Formats     | float, double, q15, q31 and Q4.27                                                                |
///
/// Its requirements, @reqref{CAT-DYNAMICS-DESIGN-001} to @reqref{CAT-DYNAMICS-DESIGN-005}, are in
/// `requirements/dynamics_design.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_DYNAMICS_DESIGN_H
#define CATENAE_DYNAMICS_DESIGN_H

#include <cstdint>
#include <limits>
#include <type_traits>

#include "catenae/check.h"
#include "catenae/expected.h"
#include "catenae/log_domain.h"
#include "catenae/namespace.h"
#include "catenae/sample_format.h"
#include "catenae/with.h"

CATENAE_BEGIN_NAMESPACE


/// What a compressor is designed from. `compressor_spec{}` is 4:1 above -18 dB with a hard knee and
/// no make-up, its times 10 ms and 100 ms at a rate of 48 kHz.
struct compressor_spec {
    double threshold_db   = -18.0;  ///< T, dB re full scale
    double ratio          = 4.0;    ///< R, 1 to infinity (infinity: a limiter's slope)
    double knee_db        = 0.0;    ///< W, 0 for a hard knee
    double attack_frames  = 480.0;  ///< the attack's time constant, frames
    double release_frames = 4800.0; ///< the release's time constant, frames
    double makeup_db      = 0.0;    ///< M, applied after the reduction

    /// A copy with this `threshold_db`.
    constexpr compressor_spec with_threshold_db(double value) const noexcept {
        return with(*this, &compressor_spec::threshold_db, value);
    }

    /// A copy with this `ratio`.
    constexpr compressor_spec with_ratio(double value) const noexcept {
        return with(*this, &compressor_spec::ratio, value);
    }

    /// A copy with this `knee_db`.
    constexpr compressor_spec with_knee_db(double value) const noexcept {
        return with(*this, &compressor_spec::knee_db, value);
    }

    /// A copy with this `attack_frames`.
    constexpr compressor_spec with_attack_frames(double value) const noexcept {
        return with(*this, &compressor_spec::attack_frames, value);
    }

    /// A copy with this `release_frames`.
    constexpr compressor_spec with_release_frames(double value) const noexcept {
        return with(*this, &compressor_spec::release_frames, value);
    }

    /// A copy with this `makeup_db`.
    constexpr compressor_spec with_makeup_db(double value) const noexcept {
        return with(*this, &compressor_spec::makeup_db, value);
    }
};


/// What a look-ahead limiter is designed from. `limiter_spec{}` is a ceiling of -1 dB, its release
/// 50 ms at a rate of 48 kHz.
struct limiter_spec {
    double threshold_db   = -1.0;   ///< the ceiling, dB re full scale
    double release_frames = 2400.0; ///< the release's time constant, frames

    /// A copy with this `threshold_db`.
    constexpr limiter_spec with_threshold_db(double value) const noexcept {
        return with(*this, &limiter_spec::threshold_db, value);
    }

    /// A copy with this `release_frames`.
    constexpr limiter_spec with_release_frames(double value) const noexcept {
        return with(*this, &limiter_spec::release_frames, value);
    }
};


/// What an expander is designed from. `expander_spec{}` is 2:1 below -50 dB with a hard knee, at
/// most 40 dB, with no hold, its times 1 ms and 100 ms at a rate of 48 kHz.
struct expander_spec {
    double        threshold_db   = -50.0;  ///< T, dB re full scale: below it the level is expanded
    double        ratio          = 2.0;    ///< R, 1 to infinity (infinity: a gate)
    double        knee_db        = 0.0;    ///< W, 0 for a hard knee
    double        range_db       = 40.0;   ///< the most it cuts, dB, above 0
    double        attack_frames  = 48.0;   ///< the opening's time constant, frames
    std::uint32_t hold_frames    = 0;      ///< frames it stays open after the level falls
    double        release_frames = 4800.0; ///< the closing's time constant, frames

    /// A copy with this `threshold_db`.
    constexpr expander_spec with_threshold_db(double value) const noexcept {
        return with(*this, &expander_spec::threshold_db, value);
    }

    /// A copy with this `ratio`.
    constexpr expander_spec with_ratio(double value) const noexcept {
        return with(*this, &expander_spec::ratio, value);
    }

    /// A copy with this `knee_db`.
    constexpr expander_spec with_knee_db(double value) const noexcept {
        return with(*this, &expander_spec::knee_db, value);
    }

    /// A copy with this `range_db`.
    constexpr expander_spec with_range_db(double value) const noexcept {
        return with(*this, &expander_spec::range_db, value);
    }

    /// A copy with this `attack_frames`.
    constexpr expander_spec with_attack_frames(double value) const noexcept {
        return with(*this, &expander_spec::attack_frames, value);
    }

    /// A copy with this `hold_frames`.
    constexpr expander_spec with_hold_frames(std::uint32_t value) const noexcept {
        return with(*this, &expander_spec::hold_frames, value);
    }

    /// A copy with this `release_frames`.
    constexpr expander_spec with_release_frames(double value) const noexcept {
        return with(*this, &expander_spec::release_frames, value);
    }
};


/// A compressor's numbers, in nepers and one-pole coefficients.
template <typename T>
struct compressor_numbers {
    T threshold;          ///< T
    T half_knee;          ///< W / 2
    T above;              ///< 1 - 1 / R: the reduction per neper above the knee
    T knee_scale;         ///< (1 - 1 / R) / (2 W), 0 for a hard knee
    T makeup;             ///< M
    T attack;             ///< exp(-1 / tau), the attack's
    T attack_complement;  ///< 1 - it, made as -expm1(-1 / tau)
    T release;            ///< the release's coefficient
    T release_complement; ///< 1 - it
};


/// A limiter's numbers.
template <typename T>
struct limiter_numbers {
    T threshold;          ///< T, nepers
    T ceiling;            ///< exp(T), the largest magnitude it writes
    T release;            ///< the release's coefficient
    T release_complement; ///< 1 - it
};


/// An expander's numbers.
template <typename T>
struct expander_numbers {
    T             threshold;          ///< T
    T             half_knee;          ///< W / 2
    T             below;              ///< R - 1: the reduction per neper below the knee
    T             knee_scale;         ///< (R - 1) / (2 W), 0 for a hard knee
    T             range;              ///< the most it cuts, nepers
    T             attack;             ///< the opening's coefficient
    T             attack_complement;  ///< 1 - it
    T             release;            ///< the closing's coefficient
    T             release_complement; ///< 1 - it
    std::uint32_t hold;               ///< frames
};


/// A compressor's numbers in fixed point (the card's formats).
template <>
struct compressor_numbers<std::int32_t> {
    std::int32_t threshold;    ///< T, bits in Q7.24
    std::int32_t half_knee;    ///< W / 2, bits in Q7.24
    std::int32_t above;        ///< 1 - 1 / R in Q1.30
    std::int32_t knee_inverse; ///< 1 / (2W) a bit, its mantissa in [2^30, 2^31); 0 for a hard knee
    std::int32_t knee_shift;   ///< t x knee_inverse >> knee_shift is t / (2W) in Q0.31
    std::int32_t makeup;       ///< M, bits in Q7.24, below 4 bits
    std::int32_t attack;       ///< exp(-1 / tau) in Q0.31; its complement is 2^31 less it
    std::int32_t release;      ///< the release's
};


/// A limiter's numbers in fixed point.
template <>
struct limiter_numbers<std::int32_t> {
    std::int32_t threshold; ///< T, bits in Q7.24
    std::int32_t ceiling;   ///< 2^T in the sample's units, rounded down, at least 1
    std::int32_t release;   ///< the release's coefficient in Q0.31
};


/// An expander's numbers in fixed point.
template <>
struct expander_numbers<std::int32_t> {
    std::int32_t  threshold;    ///< T, bits in Q7.24
    std::int32_t  half_knee;    ///< W / 2, bits in Q7.24
    std::int32_t  below;        ///< R - 1 in Q16.16; its largest value a gate
    std::int32_t  knee_inverse; ///< 1 / (2W) a bit, its mantissa; 0 for a hard knee
    std::int32_t  knee_shift;   ///< t x knee_inverse >> knee_shift is t / (2W) in Q0.31
    std::int32_t  range;        ///< the most it cuts, bits in Q7.24
    std::int32_t  attack;       ///< the opening's coefficient in Q0.31
    std::int32_t  release;      ///< the closing's coefficient in Q0.31
    std::uint32_t hold;         ///< frames
};


namespace detail {

    /// What a dynamics design holds its numbers in: the sample's own type when it
    /// floats, an int32 of the card's fixed-point formats otherwise.
    template <typename S>
    using dynamics_value_t = std::conditional_t<format_traits<S>::is_fixed_point, std::int32_t, storage_t<S>>;

    /// 200 dB in bits, Q7.24 (10 log2 10 bits): the largest level a design is made for.
    inline constexpr std::int32_t k_dynamics_fixed_bound = 557327052;

    /// 100 dB in Q7.24: the largest half knee.
    inline constexpr std::int32_t k_dynamics_fixed_half_bound = 278663526;

    /// 4 bits in Q7.24 (+24.08 dB): the make-up gain Q4.27 cannot apply.
    inline constexpr std::int32_t k_dynamics_fixed_makeup = 4 * one_q7_24;

    /// A gate's slope: R - 1 at its largest.
    inline constexpr std::int32_t k_dynamics_gate = 2147483647;

    /// -192 dB in bits, Q7.24: the lowest a compressor's knee or a limiter's threshold reaches,
    /// above silence's level of -32 bits (-192.66 dB) by more than rounding moves either.
    inline constexpr std::int32_t k_dynamics_fixed_lowest = -535033970;

    /// -192 dB in nepers: the lowest a compressor's knee or a limiter's threshold reaches, above
    /// the level of silence, 2^-32 (-192.66 dB), by more than rounding moves either.
    template <typename T>
    inline constexpr T k_dynamics_lowest = T(-22.104816892742838566572717964969896);

    // The compiled designers (src/dynamics_design.cpp): design-time arithmetic in double, and
    // the checks of a spec its requirements name. `from_spec()` rounds to S and checks what rounding
    // can break.

    /// A compressor's numbers in double, or why there are none.
    expected<compressor_numbers<double>, status> compressor_numbers_of(const compressor_spec& spec) noexcept;

    /// A limiter's numbers in double, or why there are none.
    expected<limiter_numbers<double>, status> limiter_numbers_of(const limiter_spec& spec) noexcept;

    /// An expander's numbers in double, or why there are none.
    expected<expander_numbers<double>, status> expander_numbers_of(const expander_spec& spec) noexcept;

    /// A compressor's numbers in fixed point, from its double ones (the card's formats).
    expected<compressor_numbers<std::int32_t>, status> fixed_numbers_of(const compressor_numbers<double>& n) noexcept;

    /// A limiter's numbers in fixed point, its ceiling in units of 2^-`fraction_bits`
    /// at most `largest`.
    expected<limiter_numbers<std::int32_t>, status> fixed_numbers_of(const limiter_numbers<double>& n,
                                                                     int fraction_bits, std::int32_t largest) noexcept;

    /// An expander's numbers in fixed point.
    expected<expander_numbers<std::int32_t>, status> fixed_numbers_of(const expander_numbers<double>& n) noexcept;

    /// Whether x is finite (false for a NaN).
    template <typename T>
    constexpr bool dynamics_finite(T x) noexcept {
        return x <= std::numeric_limits<T>::max() && x >= -std::numeric_limits<T>::max();
    }

    /// Whether x is at least 0, infinity allowed (false for a NaN).
    template <typename T>
    constexpr bool dynamics_not_negative(T x) noexcept {
        return x >= T{0};
    }

    /// Whether a coefficient and its complement are a one-pole's: alpha in [0, 1), its
    /// complement in (0, 1].
    template <typename T>
    constexpr bool one_pole(T alpha, T complement) noexcept {
        return alpha >= T{0} && alpha < T{1} && complement > T{0} && complement <= T{1};
    }

    template <typename T>
    constexpr bool valid_numbers(const compressor_numbers<T>& n) noexcept {
        return dynamics_finite(n.threshold) && dynamics_finite(n.half_knee) && n.half_knee >= T{0} && n.above >= T{0}
               && n.above <= T{1} && dynamics_finite(n.knee_scale) && n.knee_scale >= T{0} && dynamics_finite(n.makeup)
               && n.threshold - n.half_knee >= k_dynamics_lowest<T> && one_pole(n.attack, n.attack_complement)
               && one_pole(n.release, n.release_complement);
    }

    template <typename T>
    constexpr bool valid_numbers(const limiter_numbers<T>& n) noexcept {
        return dynamics_finite(n.threshold) && n.threshold >= k_dynamics_lowest<T> && dynamics_finite(n.ceiling)
               && n.ceiling > T{0} && one_pole(n.release, n.release_complement);
    }

    template <typename T>
    constexpr bool valid_numbers(const expander_numbers<T>& n) noexcept {
        return dynamics_finite(n.threshold) && dynamics_finite(n.half_knee) && n.half_knee >= T{0}
               && dynamics_not_negative(n.below) && dynamics_not_negative(n.knee_scale) && dynamics_finite(n.range)
               && n.range > T{0} && one_pole(n.attack, n.attack_complement)
               && one_pole(n.release, n.release_complement);
    }

    /// Whether a level in Q7.24 is within 200 dB, the largest a design is made for.
    constexpr bool fixed_level(std::int32_t x) noexcept {
        return x >= -k_dynamics_fixed_bound && x <= k_dynamics_fixed_bound;
    }

    /// Whether a knee's numbers are a hard knee's or a mantissa and shift for its width.
    constexpr bool fixed_knee(std::int32_t half, std::int32_t inverse, std::int32_t shift) noexcept {
        const bool hard = half == 0 && inverse == 0;
        return hard
               || (half > 0 && half <= k_dynamics_fixed_half_bound && inverse >= one_q7_24 * 64 && shift >= 0
                   && shift <= 31);
    }

    /// Whether a Q0.31 one-pole coefficient is below 1.
    constexpr bool fixed_pole(std::int32_t alpha) noexcept {
        return alpha >= 0;
    }

    constexpr bool valid_fixed(const compressor_numbers<std::int32_t>& n, std::int32_t) noexcept {
        return fixed_level(n.threshold) && fixed_knee(n.half_knee, n.knee_inverse, n.knee_shift)
               && n.threshold - n.half_knee >= k_dynamics_fixed_lowest && n.above >= 0 && n.above <= one_q7_24 * 64
               && n.makeup >= -k_dynamics_fixed_bound && n.makeup < k_dynamics_fixed_makeup && fixed_pole(n.attack)
               && fixed_pole(n.release);
    }

    constexpr bool valid_fixed(const limiter_numbers<std::int32_t>& n, std::int32_t largest) noexcept {
        return fixed_level(n.threshold) && n.threshold >= k_dynamics_fixed_lowest && n.ceiling >= 1
               && n.ceiling <= largest && fixed_pole(n.release);
    }

    constexpr bool valid_fixed(const expander_numbers<std::int32_t>& n, std::int32_t) noexcept {
        return fixed_level(n.threshold) && fixed_knee(n.half_knee, n.knee_inverse, n.knee_shift) && n.below >= 0
               && n.range > 0 && n.range <= k_dynamics_fixed_bound && fixed_pole(n.attack) && fixed_pole(n.release);
    }

    /// Every number of a design in double, rounded to T.
    template <typename T>
    constexpr compressor_numbers<T> rounded(const compressor_numbers<double>& n) noexcept {
        return {static_cast<T>(n.threshold),         static_cast<T>(n.half_knee), static_cast<T>(n.above),
                static_cast<T>(n.knee_scale),        static_cast<T>(n.makeup),    static_cast<T>(n.attack),
                static_cast<T>(n.attack_complement), static_cast<T>(n.release),   static_cast<T>(n.release_complement)};
    }

    template <typename T>
    constexpr limiter_numbers<T> rounded(const limiter_numbers<double>& n) noexcept {
        return {static_cast<T>(n.threshold), static_cast<T>(n.ceiling), static_cast<T>(n.release),
                static_cast<T>(n.release_complement)};
    }

    template <typename T>
    constexpr expander_numbers<T> rounded(const expander_numbers<double>& n) noexcept {
        return {static_cast<T>(n.threshold),
                static_cast<T>(n.half_knee),
                static_cast<T>(n.below),
                static_cast<T>(n.knee_scale),
                static_cast<T>(n.range),
                static_cast<T>(n.attack),
                static_cast<T>(n.attack_complement),
                static_cast<T>(n.release),
                static_cast<T>(n.release_complement),
                n.hold};
    }

    /// A dynamics design: its numbers, made by `from_spec()` from a spec or checked from a
    /// table. `Numbers` is the numbers' template, `Spec` the spec, `Of` the designer.
    template <typename S, template <typename> class Numbers, typename Spec,
              expected<Numbers<double>, status> (*Of)(const Spec&) noexcept>
    class dynamics_design {
        static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value || std::is_same<S, q15>::value
                          || std::is_same<S, q31>::value || std::is_same<S, q4_27>::value,
                      "catenae: a dynamics design is float, double, q15, q31 or Q4.27");
        static constexpr bool k_is_fixed = format_traits<S>::is_fixed_point;

      public:
        using value_type   = dynamics_value_t<S>; ///< what its numbers are held in
        using numbers_type = Numbers<value_type>; ///< the numbers
        using spec_type    = Spec;                ///< what from_spec() takes

        /// The design for `spec`, or the status its requirements name. Outside the audio path.
        static expected<dynamics_design, status> from_spec(const spec_type& spec) noexcept {
            const expected<Numbers<double>, status> exact = Of(spec);
            if (!exact) {
                return unexpected(exact.error());
            }
            if constexpr (k_is_fixed) {
                const expected<numbers_type, status> n = fixed(*exact);
                if (!n) {
                    return unexpected(n.error());
                }
                // Read once, where the check above proves it: a second read after the
                // out-of-line valid() keeps the check, and a handler, in the image.
                const numbers_type& made = *n;
                if (!valid(made)) {
                    return unexpected(status::out_of_range);
                }
                return dynamics_design(made);
            }
            else {
                const numbers_type n = rounded<value_type>(*exact);
                if (!valid(n)) {
                    return unexpected(status::out_of_range);
                }
                return dynamics_design(n);
            }
        }

        /// A design from its numbers, checked: the card's ranges, in S. A table that fails
        /// does not initialise a constant; at run time it reaches the handler.
        static constexpr dynamics_design from_table(const numbers_type& numbers) noexcept {
            check_always(valid(numbers), check::table_rejected);
            return dynamics_design(numbers);
        }

        /// The numbers its stage runs.
        constexpr const numbers_type& numbers() const noexcept {
            return m_numbers;
        }

      private:
        /// The largest sample of S, in its storage.
        static constexpr std::int32_t k_largest = static_cast<std::int32_t>(std::numeric_limits<storage_t<S>>::max());

        /// Whether numbers are within the card's ranges, in S.
        static constexpr bool valid(const numbers_type& n) noexcept {
            if constexpr (k_is_fixed) {
                return valid_fixed(n, k_largest);
            }
            else {
                return valid_numbers(n);
            }
        }

        /// The double design's numbers in fixed point; the limiter's ceiling in S's units.
        static expected<numbers_type, status> fixed(const Numbers<double>& exact) noexcept {
            if constexpr (std::is_same<Numbers<double>, limiter_numbers<double>>::value) {
                return fixed_numbers_of(exact, format_traits<S>::fraction_bits, k_largest);
            }
            else {
                return fixed_numbers_of(exact);
            }
        }

        constexpr explicit dynamics_design(const numbers_type& numbers) noexcept
        : m_numbers(numbers) {}

        numbers_type m_numbers;
    };

} // namespace detail


/// A compressor's design in S.
template <typename S>
using compressor_design =
    detail::dynamics_design<S, compressor_numbers, compressor_spec, &detail::compressor_numbers_of>;

/// A look-ahead limiter's design in S.
template <typename S>
using limiter_design = detail::dynamics_design<S, limiter_numbers, limiter_spec, &detail::limiter_numbers_of>;

/// An expander's design in S.
template <typename S>
using expander_design = detail::dynamics_design<S, expander_numbers, expander_spec, &detail::expander_numbers_of>;


CATENAE_END_NAMESPACE

#endif // CATENAE_DYNAMICS_DESIGN_H
