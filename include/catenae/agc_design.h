/// @file agc_design.h
/// @brief An automatic gain control's design: the numbers an `agc` runs, made from a spec in dB
/// and frames, or checked from a table.
///
/// An `agc_spec` names a target level, the most the gain raises and lowers, a gate, four time
/// constants and a reference added to every level (0, or -0.691 dB for levels in LUFS);
/// `agc_design<S, Ch>::from_spec()` turns it, with a weight for each channel, into the numbers the
/// stage runs. Levels are in nepers, as the other dynamics designs' are; the gate is a mean square;
/// each time constant tau, in frames, is held as the one-pole's step -expm1(-1 / tau), made in
/// double, 1 for a time of 0. The designer's arithmetic is compiled, in double, beside the
/// family's; `from_spec()` rounds its numbers and the weights to S once and then checks, in S, what
/// rounding can break. `from_table()` takes numbers already made and checks them: a table that
/// fails does not initialise a constant, and at run time reaches `check::table_rejected`. In q15,
/// q31 and Q4.27 the numbers are integers, each rounded half away from 0 from the double design:
/// levels in bits of amplitude as Q7.24, the gate in the power's units of 2^-P of full scale
/// squared (P = 52 - ceil(log2 Ch)), each time held as exp(-1 / tau) in Q0.32, 2^32 less its
/// step, and each weight in Q2.14. `from_spec()` refuses there too what the integers cannot hold.
///
/// | Contract   |                                                                                          |
/// |------------|------------------------------------------------------------------------------------------|
/// | Spec       | target, the two gain limits and the gate in dB; integration, gate, attack, release frames |
/// | Numbers    | target and limits in nepers, the gate a mean square, four steps, a weight per channel;   |
/// |            | in fixed point bits in Q7.24, the gate in units, four coefficients in Q0.32, Q2.14       |
/// | Refuses    | `invalid_argument`: a NaN, an infinity, a limit on the wrong side of 0, a negative time, |
/// |            | a negative weight, every weight 0; `out_of_range`: a level past 200 dB, a gate below     |
/// |            | -190 dB, a weight or a step that rounding to S makes infinite, 0 or subnormal; in fixed  |
/// |            | point a most gain from 4 bits, a gate whose units round to 0, a weight whose word is     |
/// |            | 65536 or more or rounds to 0 from above it, a time whose step rounds to 0 in Q0.32       |
/// | Table      | `from_table()`: finite, the gate above 0, the limits on their sides of 0, each step in   |
/// |            | (0, 1] and normal, the weights not negative and not all 0; in fixed point the target and |
/// |            | the least gain within 200 dB, the most gain below 4 bits, the gate in [1, 2^62] units    |
/// | Cost       | `from_spec()`, on the caller's stack, outside the audio path: a few `exp` and `expm1`    |
/// | Formats    | float, double, q15, q31 and Q4.27                                                        |
///
/// Its requirements, @reqref{CAT-AGC-DESIGN-001} to @reqref{CAT-AGC-DESIGN-009}, are in
/// `requirements/agc.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_AGC_DESIGN_H
#define CATENAE_AGC_DESIGN_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>

#include "catenae/check.h"
#include "catenae/dynamics_design.h"
#include "catenae/expected.h"
#include "catenae/namespace.h"
#include "catenae/sample_format.h"
#include "catenae/with.h"

CATENAE_BEGIN_NAMESPACE


/// What an agc is designed from. `agc_spec{}` is a microphone's leveler at a rate of 48 kHz: toward
/// -20 dB, raised by 24 dB at most and lowered by 12, the gain moving at or above -50 dB; the mean
/// over 200 ms, the gate's envelope over 10 ms, the gain falling in 250 ms and rising in 3.125 s.
struct agc_spec {
    double target_db          = -20.0;    ///< the level the output is brought toward, dB re full scale
    double max_gain_db        = 24.0;     ///< the most it raises, 0 or above
    double min_gain_db        = -12.0;    ///< the most it lowers, 0 or below
    double gate_db            = -50.0;    ///< the gain moves only while the level is at or above this
    double integration_frames = 9600.0;   ///< the mean's time constant, frames
    double gate_frames        = 480.0;    ///< the envelope's time constant, frames
    double attack_frames      = 12000.0;  ///< the gain's time constant when it falls, frames
    double release_frames     = 150000.0; ///< the gain's time constant when it rises, frames
    double reference_db       = 0.0;      ///< added to every level: 0, or -0.691 for levels in LUFS

    /// A copy with this `target_db`.
    constexpr agc_spec with_target_db(double value) const noexcept {
        return with(*this, &agc_spec::target_db, value);
    }

    /// A copy with this `max_gain_db`.
    constexpr agc_spec with_max_gain_db(double value) const noexcept {
        return with(*this, &agc_spec::max_gain_db, value);
    }

    /// A copy with this `min_gain_db`.
    constexpr agc_spec with_min_gain_db(double value) const noexcept {
        return with(*this, &agc_spec::min_gain_db, value);
    }

    /// A copy with this `gate_db`.
    constexpr agc_spec with_gate_db(double value) const noexcept {
        return with(*this, &agc_spec::gate_db, value);
    }

    /// A copy with this `integration_frames`.
    constexpr agc_spec with_integration_frames(double value) const noexcept {
        return with(*this, &agc_spec::integration_frames, value);
    }

    /// A copy with this `gate_frames`.
    constexpr agc_spec with_gate_frames(double value) const noexcept {
        return with(*this, &agc_spec::gate_frames, value);
    }

    /// A copy with this `attack_frames`.
    constexpr agc_spec with_attack_frames(double value) const noexcept {
        return with(*this, &agc_spec::attack_frames, value);
    }

    /// A copy with this `release_frames`.
    constexpr agc_spec with_release_frames(double value) const noexcept {
        return with(*this, &agc_spec::release_frames, value);
    }

    /// A copy with this `reference_db`.
    constexpr agc_spec with_reference_db(double value) const noexcept {
        return with(*this, &agc_spec::reference_db, value);
    }
};


/// An agc's numbers: levels in nepers, mean squares, and one-pole steps.
template <typename T, std::size_t Ch>
struct agc_numbers {
    T                 target;       ///< the target less the reference, nepers
    T                 gate;         ///< the gate less the reference, as a mean square, above 0
    T                 max_gain;     ///< nepers, 0 or above
    T                 min_gain;     ///< nepers, 0 or below
    T                 mean_step;    ///< -expm1(-1 / integration_frames), in (0, 1]
    T                 gate_step;    ///< the envelope's
    T                 attack_step;  ///< the falling gain's
    T                 release_step; ///< the rising gain's
    std::array<T, Ch> weights;      ///< each channel's weight in the sum, 0 or above, not all 0
};


/// An agc's numbers in fixed point (the card's formats), in the order of the floating ones. Each
/// coefficient is exp(-1 / tau) in Q0.32, 2^32 less the step its time is rounded to, and 0 for a
/// time of 0.
template <std::size_t Ch>
struct agc_numbers<std::int32_t, Ch> {
    std::int32_t                  target;              ///< the target less the reference, bits in Q7.24
    std::uint64_t                 gate;                ///< the gate less the reference, in the power's units
    std::int32_t                  max_gain;            ///< bits in Q7.24, 0 or above and below 4 bits
    std::int32_t                  min_gain;            ///< bits in Q7.24, 0 or below
    std::uint32_t                 mean_coefficient;    ///< exp(-1 / integration_frames) in Q0.32
    std::uint32_t                 gate_coefficient;    ///< the envelope's
    std::uint32_t                 attack_coefficient;  ///< the falling gain's
    std::uint32_t                 release_coefficient; ///< the rising gain's
    std::array<std::uint16_t, Ch> weights;             ///< each channel's weight in Q2.14, not all 0
};


namespace detail {

    /// The eight numbers of an agc_spec in double, which the channel count does not touch.
    struct agc_scalars {
        double target;       ///< nepers
        double gate;         ///< a mean square
        double max_gain;     ///< nepers
        double min_gain;     ///< nepers
        double mean_step;    ///< -expm1(-1 / tau)
        double gate_step;    ///< the envelope's
        double attack_step;  ///< the falling gain's
        double release_step; ///< the rising gain's
    };

    /// An agc spec's numbers in double, or the status that refuses it (src/dynamics_design.cpp):
    /// every `invalid_argument` of the spec before any `out_of_range`.
    expected<agc_scalars, status> agc_scalars_of(const agc_spec& spec) noexcept;

    /// ceil(log2 n), for n of at least 1.
    constexpr int agc_ceil_log2(std::size_t n) noexcept {
        int bits = 0;
        while ((std::size_t{1} << static_cast<unsigned>(bits)) < n) {
            ++bits;
        }
        return bits;
    }

    /// P: full scale squared is 2^P of the power's units, over `Ch` channels.
    template <std::size_t Ch>
    inline constexpr int k_agc_power_bits = 52 - agc_ceil_log2(Ch);

    /// s: a weighted square in Q4.27 and Q2.14 is 2^s of the power's units.
    template <std::size_t Ch>
    inline constexpr int k_agc_power_shift = 16 + agc_ceil_log2(Ch);

    /// 2^62 units: a gate at it is above every power, so no mean reaches it.
    inline constexpr std::uint64_t k_agc_gate_most = std::uint64_t{1} << 62u;

    /// The eight numbers in fixed point, which the channel count touches only through P.
    struct agc_fixed_scalars {
        std::int32_t  target;              ///< bits in Q7.24
        std::uint64_t gate;                ///< the power's units
        std::int32_t  max_gain;            ///< bits in Q7.24
        std::int32_t  min_gain;            ///< bits in Q7.24
        std::uint32_t mean_coefficient;    ///< Q0.32
        std::uint32_t gate_coefficient;    ///< Q0.32
        std::uint32_t attack_coefficient;  ///< Q0.32
        std::uint32_t release_coefficient; ///< Q0.32
    };

    /// Double numbers in fixed point, the gate in units of 2^-`power_bits` of full scale squared,
    /// each rounded half away from 0 (src/dynamics_design.cpp); `out_of_range` for a most gain
    /// from 4 bits, a gate whose units round to 0 or a step that rounds to 0.
    expected<agc_fixed_scalars, status> agc_fixed_scalars_of(const agc_scalars& x, int power_bits) noexcept;

    /// A weight in Q2.14 rounded half away from 0, or false for a word of 65536 or more, or of 0
    /// from a weight above 0 (src/dynamics_design.cpp).
    bool agc_weight_q2_14(double weight, std::uint16_t& word) noexcept;

    /// Whether a step is a one-pole's: in (0, 1], and normal, so that no step is subnormal.
    template <typename T>
    constexpr bool agc_step(T x) noexcept {
        return x >= std::numeric_limits<T>::min() && x <= T{1};
    }

    /// Whether numbers are an agc's, in their own type: the table's check.
    template <typename T, std::size_t Ch>
    constexpr bool agc_valid(const agc_numbers<T, Ch>& n) noexcept {
        bool any = false;
        for (std::size_t c = 0; c < Ch; ++c) {
            if (!(dynamics_finite(n.weights[c]) && n.weights[c] >= T{0})) {
                return false;
            }
            any = any || n.weights[c] > T{0};
        }
        return any && dynamics_finite(n.target) && dynamics_finite(n.gate) && n.gate > T{0}
               && dynamics_finite(n.max_gain) && n.max_gain >= T{0} && dynamics_finite(n.min_gain) && n.min_gain <= T{0}
               && agc_step(n.mean_step) && agc_step(n.gate_step) && agc_step(n.attack_step) && agc_step(n.release_step);
    }

    /// Whether numbers are an agc's in fixed point: the table's check.
    template <std::size_t Ch>
    constexpr bool agc_valid(const agc_numbers<std::int32_t, Ch>& n) noexcept {
        bool any = false;
        for (std::size_t c = 0; c < Ch; ++c) {
            any = any || n.weights[c] > 0u;
        }
        return any && fixed_level(n.target) && fixed_level(n.min_gain) && n.min_gain <= 0 && n.max_gain >= 0
               && n.max_gain < k_dynamics_fixed_makeup && n.gate >= 1u && n.gate <= k_agc_gate_most;
    }

} // namespace detail


/// An agc's design over `Ch` channels in S: made only by `from_spec()` or `from_table()`.
template <typename S, std::size_t Ch>
class agc_design {
    static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value || std::is_same<S, q15>::value
                      || std::is_same<S, q31>::value || std::is_same<S, q4_27>::value,
                  "catenae: an agc is float, double, q15, q31 or Q4.27");
    static_assert(Ch >= 1 && (!format_traits<S>::is_fixed_point || Ch <= 65536),
                  "catenae: a fixed-point agc has at most 65536 channels, so that its power's shift, "
                  "16 + ceil(log2 Ch), is at most 32");
    static constexpr bool k_is_fixed = format_traits<S>::is_fixed_point;

  public:
    using value_type   = detail::dynamics_value_t<S>; ///< what its numbers are held in
    using numbers_type = agc_numbers<value_type, Ch>; ///< the numbers
    using spec_type    = agc_spec;                    ///< what from_spec() takes
    using weights_type = std::array<double, Ch>;      ///< each channel's weight, as from_spec() takes them

    /// The design for `spec`, every channel weighed 1. Outside the audio path.
    static expected<agc_design, status> from_spec(const agc_spec& spec) noexcept {
        weights_type ones{};
        for (double& w : ones) {
            w = 1.0;
        }
        return from_spec(spec, ones);
    }

    /// The design for `spec` and a weight for each channel (the card's statuses). Outside the
    /// audio path.
    static expected<agc_design, status> from_spec(const agc_spec& spec, const weights_type& weights) noexcept {
        bool weights_finite = true;
        bool any            = false;
        for (const double w : weights) {
            weights_finite = weights_finite && detail::dynamics_finite(w) && w >= 0.0;
            any            = any || w > 0.0;
        }
        const expected<detail::agc_scalars, status> exact = detail::agc_scalars_of(spec);
        if (!exact && exact.error() == status::invalid_argument) {
            return unexpected(status::invalid_argument);
        }
        if (!weights_finite || !any) {
            return unexpected(status::invalid_argument);
        }
        if (!exact) {
            return unexpected(exact.error());
        }
        numbers_type n{};
        if constexpr (k_is_fixed) {
            const expected<detail::agc_fixed_scalars, status> fixed =
                detail::agc_fixed_scalars_of(*exact, detail::k_agc_power_bits<Ch>);
            if (!fixed) {
                return unexpected(fixed.error());
            }
            const detail::agc_fixed_scalars& x = *fixed;
            n.target                           = x.target;
            n.gate                             = x.gate;
            n.max_gain                         = x.max_gain;
            n.min_gain                         = x.min_gain;
            n.mean_coefficient                 = x.mean_coefficient;
            n.gate_coefficient                 = x.gate_coefficient;
            n.attack_coefficient               = x.attack_coefficient;
            n.release_coefficient              = x.release_coefficient;
            for (std::size_t c = 0; c < Ch; ++c) {
                if (!detail::agc_weight_q2_14(weights[c], n.weights[c])) {
                    return unexpected(status::out_of_range);
                }
            }
        }
        else {
            const detail::agc_scalars& x = *exact;
            n.target                     = static_cast<value_type>(x.target);
            n.gate                       = static_cast<value_type>(x.gate);
            n.max_gain                   = static_cast<value_type>(x.max_gain);
            n.min_gain                   = static_cast<value_type>(x.min_gain);
            n.mean_step                  = static_cast<value_type>(x.mean_step);
            n.gate_step                  = static_cast<value_type>(x.gate_step);
            n.attack_step                = static_cast<value_type>(x.attack_step);
            n.release_step               = static_cast<value_type>(x.release_step);
            for (std::size_t c = 0; c < Ch; ++c) {
                n.weights[c] = static_cast<value_type>(weights[c]);
            }
        }
        if (!detail::agc_valid(n)) {
            return unexpected(status::out_of_range);
        }
        return agc_design(n);
    }

    /// A design from its numbers, checked: a table that fails does not initialise a constant; at
    /// run time it reaches the handler.
    static constexpr agc_design from_table(const numbers_type& numbers) noexcept {
        check_always(detail::agc_valid(numbers), check::table_rejected);
        return agc_design(numbers);
    }

    /// The numbers its stage runs.
    constexpr const numbers_type& numbers() const noexcept {
        return m_numbers;
    }

  private:
    constexpr explicit agc_design(const numbers_type& numbers) noexcept
    : m_numbers(numbers) {}

    numbers_type m_numbers;
};


CATENAE_END_NAMESPACE

#endif // CATENAE_AGC_DESIGN_H
