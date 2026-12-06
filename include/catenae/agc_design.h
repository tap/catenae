/// @file agc_design.h
/// @brief An automatic gain control's design: the numbers an `agc` runs, made from a spec in dB
/// and frames, or checked from a table.
///
/// An `agc_spec` names a target level, the most the gain raises and lowers, a gate, four time
/// constants and a reference added to every level (0, or -0.691 dB for levels in LUFS);
/// `agc_design<S, Ch>::make()` turns it, with a weight for each channel, into the numbers the
/// stage runs. Levels are in nepers, as the other dynamics designs' are; the gate is a mean square;
/// each time constant tau, in frames, is held as the one-pole's step -expm1(-1 / tau), made in
/// double, 1 for a time of 0. The designer's arithmetic is compiled, in double, beside the
/// family's; `make()` rounds its numbers and the weights to S once and then checks, in S, what
/// rounding can break. `from_table()` takes numbers already made and checks them: a table that
/// fails does not initialise a constant, and at run time reaches `check::table_rejected`. In q15,
/// q31 and Q4.27 the design names its spec and its weights and nothing else yet: its numbers
/// arrive with the integer arithmetic, and until then `make()` and `from_table()` do not compile.
///
/// | Contract   |                                                                                          |
/// |------------|------------------------------------------------------------------------------------------|
/// | Spec       | target, the two gain limits and the gate in dB; integration, gate, attack, release frames |
/// | Numbers    | target and limits in nepers, the gate a mean square, four steps, a weight per channel    |
/// | Refuses    | `invalid_argument`: a NaN, an infinity, a limit on the wrong side of 0, a negative time, |
/// |            | a negative weight, every weight 0; `out_of_range`: a level past 200 dB, a gate below     |
/// |            | -190 dB, a weight or a step that rounding to S makes infinite, 0 or subnormal            |
/// | Table      | `from_table()`: finite, the gate above 0, the limits on their sides of 0, each step in   |
/// |            | (0, 1] and normal, the weights not negative and not all 0                                |
/// | Cost       | `make()` runs on the caller's stack, outside the audio path: a few `exp` and `expm1`     |
/// | Formats    | float and double; q15, q31 and Q4.27 name the design and do not make one yet             |
///
/// Its requirements, @reqref{CAT-AGC-DESIGN-001} to @reqref{CAT-AGC-DESIGN-005}, are in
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
#include "catenae/detail/with.h"
#include "catenae/dynamics_design.h"
#include "catenae/expected.h"
#include "catenae/namespace.h"
#include "catenae/sample_format.h"

CATENAE_BEGIN_NAMESPACE


/// What an agc is designed from. `agc_spec{}` is a stage that does nothing: a gate at 0 dB, both
/// limits 0 and every time instant.
struct agc_spec {
    double target_db;          ///< the level the output is brought toward, dB re full scale
    double max_gain_db;        ///< the most it raises, 0 or above
    double min_gain_db;        ///< the most it lowers, 0 or below
    double gate_db;            ///< the gain moves only while the level is at or above this
    double integration_frames; ///< the mean's time constant, frames
    double gate_frames;        ///< the envelope's time constant, frames
    double attack_frames;      ///< the gain's time constant when it falls, frames
    double release_frames;     ///< the gain's time constant when it rises, frames
    double reference_db;       ///< added to every level: 0, or -0.691 for levels in LUFS

    /// A copy with this `target_db`.
    constexpr agc_spec with_target_db(double value) const noexcept {
        return detail::with(*this, &agc_spec::target_db, value);
    }

    /// A copy with this `max_gain_db`.
    constexpr agc_spec with_max_gain_db(double value) const noexcept {
        return detail::with(*this, &agc_spec::max_gain_db, value);
    }

    /// A copy with this `min_gain_db`.
    constexpr agc_spec with_min_gain_db(double value) const noexcept {
        return detail::with(*this, &agc_spec::min_gain_db, value);
    }

    /// A copy with this `gate_db`.
    constexpr agc_spec with_gate_db(double value) const noexcept {
        return detail::with(*this, &agc_spec::gate_db, value);
    }

    /// A copy with this `integration_frames`.
    constexpr agc_spec with_integration_frames(double value) const noexcept {
        return detail::with(*this, &agc_spec::integration_frames, value);
    }

    /// A copy with this `gate_frames`.
    constexpr agc_spec with_gate_frames(double value) const noexcept {
        return detail::with(*this, &agc_spec::gate_frames, value);
    }

    /// A copy with this `attack_frames`.
    constexpr agc_spec with_attack_frames(double value) const noexcept {
        return detail::with(*this, &agc_spec::attack_frames, value);
    }

    /// A copy with this `release_frames`.
    constexpr agc_spec with_release_frames(double value) const noexcept {
        return detail::with(*this, &agc_spec::release_frames, value);
    }

    /// A copy with this `reference_db`.
    constexpr agc_spec with_reference_db(double value) const noexcept {
        return detail::with(*this, &agc_spec::reference_db, value);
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

    /// What an agc design names in a floating format: its numbers' type.
    template <typename S, std::size_t Ch, bool = format_traits<S>::is_fixed_point>
    struct agc_design_names {
        using value_type   = storage_t<S>;                ///< what its numbers are held in
        using numbers_type = agc_numbers<value_type, Ch>; ///< the numbers
    };

    /// In fixed point, nothing yet: the integer numbers arrive with the integer arithmetic.
    template <typename S, std::size_t Ch>
    struct agc_design_names<S, Ch, true> {};

    /// What an agc design holds: its numbers, or in fixed point an empty stand-in.
    template <typename S, std::size_t Ch, bool = format_traits<S>::is_fixed_point>
    struct agc_held_numbers {
        using type = agc_numbers<storage_t<S>, Ch>;
    };

    /// The stand-in a fixed-point design holds.
    struct agc_no_numbers {};

    template <typename S, std::size_t Ch>
    struct agc_held_numbers<S, Ch, true> {
        using type = agc_no_numbers;
    };

} // namespace detail


/// An agc's design over `Ch` channels in S: made only by `make()` or `from_table()`.
template <typename S, std::size_t Ch>
class agc_design : public detail::agc_design_names<S, Ch> {
    static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value || std::is_same<S, q15>::value
                      || std::is_same<S, q31>::value || std::is_same<S, q4_27>::value,
                  "catenae: an agc is float, double, q15, q31 or Q4.27");
    static constexpr bool k_is_fixed = format_traits<S>::is_fixed_point;
    using held_type                  = typename detail::agc_held_numbers<S, Ch>::type;

  public:
    using spec_type    = agc_spec;               ///< what make() takes
    using weights_type = std::array<double, Ch>; ///< each channel's weight, as make() takes them

    /// The design for `spec`, every channel weighed 1. Outside the audio path.
    static expected<agc_design, status> make(const agc_spec& spec) noexcept {
        weights_type ones{};
        for (double& w : ones) {
            w = 1.0;
        }
        return make(spec, ones);
    }

    /// The design for `spec` and a weight for each channel (the card's statuses). Outside the
    /// audio path.
    static expected<agc_design, status> make(const agc_spec& spec, const weights_type& weights) noexcept {
        static_assert(!k_is_fixed, "catenae: a fixed-point agc arrives with its integer arithmetic: its contract is "
                                   "declared, and it does not run, make or take a table yet");
        if constexpr (!k_is_fixed) {
            using sample        = storage_t<S>;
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
            const detail::agc_scalars& x = *exact;
            held_type                  n{};
            n.target       = static_cast<sample>(x.target);
            n.gate         = static_cast<sample>(x.gate);
            n.max_gain     = static_cast<sample>(x.max_gain);
            n.min_gain     = static_cast<sample>(x.min_gain);
            n.mean_step    = static_cast<sample>(x.mean_step);
            n.gate_step    = static_cast<sample>(x.gate_step);
            n.attack_step  = static_cast<sample>(x.attack_step);
            n.release_step = static_cast<sample>(x.release_step);
            for (std::size_t c = 0; c < Ch; ++c) {
                n.weights[c] = static_cast<sample>(weights[c]);
            }
            if (!detail::agc_valid(n)) {
                return unexpected(status::out_of_range);
            }
            return agc_design(n);
        }
        else {
            return unexpected(status::invalid_argument);
        }
    }

    /// A design from its numbers, checked: a table that fails does not initialise a constant; at
    /// run time it reaches the handler.
    static constexpr agc_design from_table(const held_type& numbers) noexcept {
        static_assert(!k_is_fixed, "catenae: a fixed-point agc arrives with its integer arithmetic: its contract is "
                                   "declared, and it does not run, make or take a table yet");
        if constexpr (!k_is_fixed) {
            detail::check_always(detail::agc_valid(numbers), check::table_rejected);
        }
        return agc_design(numbers);
    }

    /// The numbers its stage runs; in a floating format only.
    template <typename T = S, std::enable_if_t<!format_traits<T>::is_fixed_point, int> = 0>
    constexpr const held_type& numbers() const noexcept {
        return m_numbers;
    }

  private:
    constexpr explicit agc_design(const held_type& numbers) noexcept
    : m_numbers(numbers) {}

    held_type m_numbers;
};


CATENAE_END_NAMESPACE

#endif // CATENAE_AGC_DESIGN_H
