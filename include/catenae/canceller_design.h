/// @file canceller_design.h
/// @brief An adaptive canceller's design: the numbers a `canceller` runs, made from a spec in
/// physical units by a designer in the stage's own type, or checked from a table.
///
/// A `canceller_spec` holds what a canceller is asked for at a sample rate, by its core. The Kalman
/// core's (`kalman`): Enzner and Vary's frequency-domain Kalman filter, its transition A, the
/// smoothing of the near-end spectrum, the initial uncertainty and its decay over the partitions,
/// the regularization, the transient floor, the novelty discount and the narrowband guard, and the
/// latch and the two rescues that lift its uncertainty when the path it learned is gone. The NLMS
/// core's (`nlms`): Soo and Pang's multidelay filter's normalized step, its absolute and relative
/// regularizations, the smoothing of each bin's regressor power, and its control, the IPC of
/// Gil-Cacho, van Waterschoot, Moonen and Jensen (the error's coherence with the references,
/// corrected for chance), which can scale the step and below a threshold holds it, and a transient
/// gate on the error's power. Either says whether it adapts and whether its gradient is constrained.
/// Its smoothings and counts are given at a calibration hop, in seconds, and `make()` rescales them
/// to the stage's block as MuTap's preset does: a factor f to f^r and a count n to the larger of its
/// least and floor(n / r), r the block's hop over the calibration hop. The Kalman core's novelty
/// discount and decay prior apply where the hop is within the spec's prior band, and are off
/// elsewhere. `canceller_spec::echo(rate)` is MuTap's `aec_chain_preset` at that rate, in `float`
/// with the narrowband guard; `canceller_spec<S, Refs, Mics, nlms>::defaults(rate)` is MuTap's NLMS
/// configuration's defaults. The designer works in the stage's type, so a `float` design is made
/// without one operation in `double`, and the maths library's `pow` in that type can move a
/// factor's last bits from one target to another: pins are taken over designs given as tables.
/// `from_table()` checks numbers already made: a table that fails does not initialise a constant,
/// and at run time reaches `check::table_rejected`.
///
/// | Contract  |                                                                                                  |
/// |-----------|--------------------------------------------------------------------------------------------------|
/// | A design  | `canceller_design<S, Refs, Mics, Block, Core>`, the Kalman core's or the NLMS core's               |
/// | Spec      | a rate, a calibration hop and a prior band in seconds; factors and counts at the calibration hop |
/// | Rescaled  | the near-end, regressor and coherence smoothings f to f^r, a count n to max(least, floor(n / r)) |
/// | Least     | 8 blocks of narrowband hold, 4 of rescue hold, 16 of cooldown, 6 of shadow hold                   |
/// | Refuses   | `invalid_argument`: a NaN, an infinity, a rate or a calibration hop not above 0;                 |
/// |           | `out_of_range`: a number outside MuTap's domain, a count past 2^32 - 1;                          |
/// |           | `unsupported`: the novelty discount or the narrowband guard at more than one reference           |
/// | Table     | `from_table()`, checked as `make()`'s result is; `check::table_rejected`                          |
/// | Formats   | float and double; at q31 the type compiles and `make()` does not                                 |
/// | Cost      | `make()` runs on the caller's stack, outside the audio path: a `pow` per smoothing, in its type   |
/// | Limits    | in `float`, within 10 ulps of MuTap's preset, made in `double` and rounded, and counts within 1  |
///
/// Its requirements, @reqref{CAT-CANCELLER-DESIGN-001} to @reqref{CAT-CANCELLER-DESIGN-009}, are in
/// `requirements/canceller_design.sdoc`, its limit @reqref{CAT-CANCELLER-DESIGN-007}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_CANCELLER_DESIGN_H
#define CATENAE_CANCELLER_DESIGN_H

#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>

#include "catenae/check.h"
#include "catenae/detail/with.h"
#include "catenae/expected.h"
#include "catenae/namespace.h"
#include "catenae/sample_format.h"

CATENAE_BEGIN_NAMESPACE


/// The Kalman core: a diagonal frequency-domain Kalman filter, its gain from each bin's
/// uncertainty, with no step size.
struct kalman {};

/// The NLMS core: a normalized step in each bin, controlled by the IPC and a transient gate.
struct nlms {};

/// No prewhitening: the core adapts on the signals as they are.
struct no_prewhitening {};

/// No howl guard.
struct no_guard {};


namespace detail {

    /// What a canceller's designer works in and its numbers are held in: double for a double
    /// stage, float for every other.
    template <typename S>
    using canceller_real_t = std::conditional_t<std::is_same<S, double>::value, double, float>;

} // namespace detail


/// What a canceller is designed from, in physical units: a rate in hertz, times in seconds, and
/// factors and counts at the calibration hop; its members are its core's.
template <typename S, std::size_t Refs, std::size_t Mics, typename Core = kalman,
          typename Prewhitening = no_prewhitening, typename Guard = no_guard>
struct canceller_spec;


/// The Kalman core's spec. `echo(rate)` is MuTap's echo preset.
template <typename S, std::size_t Refs, std::size_t Mics, typename Prewhitening, typename Guard>
struct canceller_spec<S, Refs, Mics, kalman, Prewhitening, Guard> {
    using real = detail::canceller_real_t<S>; ///< the type the designer works in

    real          sample_rate;         ///< hertz, above 0
    real          calibration_hop;     ///< seconds: the hop the factors and counts below are given at
    bool          adapt;               ///< whether the filter adapts; if not, it cancels with what it holds
    bool          constrained;         ///< the gradient constraint: each partition held to Block taps
    real          transition;          ///< A, in (0, 1]: the path's random walk, not rescaled
    real          noise_smoothing;     ///< the near-end spectrum's factor per calibration hop, in [0, 1)
    real          initial_uncertainty; ///< each bin's variance at reset in the first partition, above 0
    real          uncertainty_decay;   ///< from one partition to the next, in (0, 1], within the prior band
    real          regularization;      ///< added to every denominator, above 0
    real          transient_floor;     ///< 0, or the ratio past which a bin's error is its own noise floor
    real          novelty_smoothing;   ///< the novelty discount's smoothing, in [0, 1), within the band; 0 off
    real          novelty_floor;       ///< the least the discount leaves of an update, in [0, 1]
    real          prior_band_low;      ///< seconds: the shortest hop at which the two priors apply
    real          prior_band_high;     ///< seconds: the longest
    real          narrowband_guard;    ///< in [0, 1]: the concentration past which adaptation holds; 0 off
    std::uint32_t narrowband_hold;     ///< calibration hops a concentrated reference holds adaptation
    real          converge_ratio;      ///< the explained ratio the latch waits above
    std::uint32_t converge_hold;       ///< blocks it waits there, not rescaled
    real          activity_ratio;      ///< a reference block's power over its floor that is receive
    real          rescue_drop_ratio;   ///< a rescue at an explained ratio above its inverse; 0: no rescue
    std::uint32_t rescue_hold;         ///< calibration hops of it before a lift
    std::uint32_t rescue_cooldown;     ///< calibration hops after a lift in which neither rescue counts
    real          shadow_transition;   ///< the shadow's A, in (0, 1]
    real          shadow_ratio;        ///< the main residual's power over the shadow's that counts
    std::uint32_t shadow_hold;         ///< calibration hops of it before a lift

    /// MuTap's echo preset at `rate` (`aec_chain_preset`'s canceller and its rescues): A 0.9998,
    /// smoothing 0.9 and the narrowband guard 0.8 for 187 hops at 256 frames and 48 kHz, an initial
    /// uncertainty of 10, the two priors (0.8, a floor of 0.1, a decay of 0.5) at hops of 6 to 12
    /// ms; the guard in `float` alone, as MuTap's is.
    static constexpr canceller_spec echo(real rate) noexcept {
        canceller_spec spec{};
        spec.sample_rate         = rate;
        spec.calibration_hop     = real(256) / real(48000);
        spec.adapt               = true;
        spec.constrained         = true;
        spec.transition          = real(0.9998);
        spec.noise_smoothing     = real(0.9);
        spec.initial_uncertainty = real(10);
        spec.uncertainty_decay   = real(0.5);
        spec.regularization      = real(1e-12);
        spec.transient_floor     = real(0);
        spec.novelty_smoothing   = real(0.8);
        spec.novelty_floor       = real(0.1);
        spec.prior_band_low      = real(0.006);
        spec.prior_band_high     = real(0.012);
        spec.narrowband_guard    = std::is_same<S, double>::value ? real(0) : real(0.8);
        spec.narrowband_hold     = 187;
        spec.converge_ratio      = real(0.9);
        spec.converge_hold       = 20;
        spec.activity_ratio      = real(16);
        spec.rescue_drop_ratio   = real(0.5);
        spec.rescue_hold         = 24;
        spec.rescue_cooldown     = 375;
        spec.shadow_transition   = real(0.999);
        spec.shadow_ratio        = real(2);
        spec.shadow_hold         = 56;
        return spec;
    }

    /// A copy with this `sample_rate`.
    constexpr canceller_spec with_sample_rate(real value) const noexcept {
        return detail::with(*this, &canceller_spec::sample_rate, value);
    }

    /// A copy with this `calibration_hop`.
    constexpr canceller_spec with_calibration_hop(real value) const noexcept {
        return detail::with(*this, &canceller_spec::calibration_hop, value);
    }

    /// A copy with this `adapt`.
    constexpr canceller_spec with_adapt(bool value) const noexcept {
        return detail::with(*this, &canceller_spec::adapt, value);
    }

    /// A copy with this `constrained`.
    constexpr canceller_spec with_constrained(bool value) const noexcept {
        return detail::with(*this, &canceller_spec::constrained, value);
    }

    /// A copy with this `transition`.
    constexpr canceller_spec with_transition(real value) const noexcept {
        return detail::with(*this, &canceller_spec::transition, value);
    }

    /// A copy with this `noise_smoothing`.
    constexpr canceller_spec with_noise_smoothing(real value) const noexcept {
        return detail::with(*this, &canceller_spec::noise_smoothing, value);
    }

    /// A copy with this `initial_uncertainty`.
    constexpr canceller_spec with_initial_uncertainty(real value) const noexcept {
        return detail::with(*this, &canceller_spec::initial_uncertainty, value);
    }

    /// A copy with this `uncertainty_decay`.
    constexpr canceller_spec with_uncertainty_decay(real value) const noexcept {
        return detail::with(*this, &canceller_spec::uncertainty_decay, value);
    }

    /// A copy with this `regularization`.
    constexpr canceller_spec with_regularization(real value) const noexcept {
        return detail::with(*this, &canceller_spec::regularization, value);
    }

    /// A copy with this `transient_floor`.
    constexpr canceller_spec with_transient_floor(real value) const noexcept {
        return detail::with(*this, &canceller_spec::transient_floor, value);
    }

    /// A copy with this `novelty_smoothing`.
    constexpr canceller_spec with_novelty_smoothing(real value) const noexcept {
        return detail::with(*this, &canceller_spec::novelty_smoothing, value);
    }

    /// A copy with this `novelty_floor`.
    constexpr canceller_spec with_novelty_floor(real value) const noexcept {
        return detail::with(*this, &canceller_spec::novelty_floor, value);
    }

    /// A copy with this `prior_band_low`.
    constexpr canceller_spec with_prior_band_low(real value) const noexcept {
        return detail::with(*this, &canceller_spec::prior_band_low, value);
    }

    /// A copy with this `prior_band_high`.
    constexpr canceller_spec with_prior_band_high(real value) const noexcept {
        return detail::with(*this, &canceller_spec::prior_band_high, value);
    }

    /// A copy with this `narrowband_guard`.
    constexpr canceller_spec with_narrowband_guard(real value) const noexcept {
        return detail::with(*this, &canceller_spec::narrowband_guard, value);
    }

    /// A copy with this `narrowband_hold`.
    constexpr canceller_spec with_narrowband_hold(std::uint32_t value) const noexcept {
        return detail::with(*this, &canceller_spec::narrowband_hold, value);
    }

    /// A copy with this `converge_ratio`.
    constexpr canceller_spec with_converge_ratio(real value) const noexcept {
        return detail::with(*this, &canceller_spec::converge_ratio, value);
    }

    /// A copy with this `converge_hold`.
    constexpr canceller_spec with_converge_hold(std::uint32_t value) const noexcept {
        return detail::with(*this, &canceller_spec::converge_hold, value);
    }

    /// A copy with this `activity_ratio`.
    constexpr canceller_spec with_activity_ratio(real value) const noexcept {
        return detail::with(*this, &canceller_spec::activity_ratio, value);
    }

    /// A copy with this `rescue_drop_ratio`.
    constexpr canceller_spec with_rescue_drop_ratio(real value) const noexcept {
        return detail::with(*this, &canceller_spec::rescue_drop_ratio, value);
    }

    /// A copy with this `rescue_hold`.
    constexpr canceller_spec with_rescue_hold(std::uint32_t value) const noexcept {
        return detail::with(*this, &canceller_spec::rescue_hold, value);
    }

    /// A copy with this `rescue_cooldown`.
    constexpr canceller_spec with_rescue_cooldown(std::uint32_t value) const noexcept {
        return detail::with(*this, &canceller_spec::rescue_cooldown, value);
    }

    /// A copy with this `shadow_transition`.
    constexpr canceller_spec with_shadow_transition(real value) const noexcept {
        return detail::with(*this, &canceller_spec::shadow_transition, value);
    }

    /// A copy with this `shadow_ratio`.
    constexpr canceller_spec with_shadow_ratio(real value) const noexcept {
        return detail::with(*this, &canceller_spec::shadow_ratio, value);
    }

    /// A copy with this `shadow_hold`.
    constexpr canceller_spec with_shadow_hold(std::uint32_t value) const noexcept {
        return detail::with(*this, &canceller_spec::shadow_hold, value);
    }
};


/// The NLMS core's spec. `defaults(rate)` is MuTap's NLMS configuration's defaults.
template <typename S, std::size_t Refs, std::size_t Mics, typename Prewhitening, typename Guard>
struct canceller_spec<S, Refs, Mics, nlms, Prewhitening, Guard> {
    using real = detail::canceller_real_t<S>; ///< the type the designer works in

    real sample_rate;             ///< hertz, above 0
    real calibration_hop;         ///< seconds: the hop the two smoothings below are given at
    bool adapt;                   ///< whether the filter adapts; if not, it cancels with what it holds
    bool constrained;             ///< the gradient constraint: each partition held to Block taps
    real step_size;               ///< mu, in (0, 2)
    real regularization;          ///< added to every normalizer, above 0: a floor for silence
    real power_smoothing;         ///< each bin's regressor power's factor per calibration hop, in [0, 1)
    real relative_regularization; ///< the fraction of the mean power added to every normalizer, 0 or above
    real ipc_smoothing;           ///< the coherence spectra's factor per calibration hop, in [0, 1)
    bool ipc_step_scaling;        ///< whether the step is scaled by the IPC squared
    real ipc_freeze_threshold;    ///< the IPC below which the filter holds, in [0, 1]; 0 off
    real transient_freeze_ratio;  ///< an error block's power over its smoothed power that holds; 0 off

    /// MuTap's `partitioned_fdaf` at its defaults (a step of 0.5, an absolute regularization of
    /// 1e-12 and a relative one of 1e-2, no power smoothing, the coherence smoothed by 0.95, no IPC
    /// control and no transient gate), its smoothings read at 256 frames at 48 kHz, at `rate`.
    static constexpr canceller_spec defaults(real rate) noexcept {
        canceller_spec spec{};
        spec.sample_rate             = rate;
        spec.calibration_hop         = real(256) / real(48000);
        spec.adapt                   = true;
        spec.constrained             = true;
        spec.step_size               = real(0.5);
        spec.regularization          = real(1e-12);
        spec.power_smoothing         = real(0);
        spec.relative_regularization = real(1e-2);
        spec.ipc_smoothing           = real(0.95);
        spec.ipc_step_scaling        = false;
        spec.ipc_freeze_threshold    = real(0);
        spec.transient_freeze_ratio  = real(0);
        return spec;
    }

    /// A copy with this `sample_rate`.
    constexpr canceller_spec with_sample_rate(real value) const noexcept {
        return detail::with(*this, &canceller_spec::sample_rate, value);
    }

    /// A copy with this `calibration_hop`.
    constexpr canceller_spec with_calibration_hop(real value) const noexcept {
        return detail::with(*this, &canceller_spec::calibration_hop, value);
    }

    /// A copy with this `adapt`.
    constexpr canceller_spec with_adapt(bool value) const noexcept {
        return detail::with(*this, &canceller_spec::adapt, value);
    }

    /// A copy with this `constrained`.
    constexpr canceller_spec with_constrained(bool value) const noexcept {
        return detail::with(*this, &canceller_spec::constrained, value);
    }

    /// A copy with this `step_size`.
    constexpr canceller_spec with_step_size(real value) const noexcept {
        return detail::with(*this, &canceller_spec::step_size, value);
    }

    /// A copy with this `regularization`.
    constexpr canceller_spec with_regularization(real value) const noexcept {
        return detail::with(*this, &canceller_spec::regularization, value);
    }

    /// A copy with this `power_smoothing`.
    constexpr canceller_spec with_power_smoothing(real value) const noexcept {
        return detail::with(*this, &canceller_spec::power_smoothing, value);
    }

    /// A copy with this `relative_regularization`.
    constexpr canceller_spec with_relative_regularization(real value) const noexcept {
        return detail::with(*this, &canceller_spec::relative_regularization, value);
    }

    /// A copy with this `ipc_smoothing`.
    constexpr canceller_spec with_ipc_smoothing(real value) const noexcept {
        return detail::with(*this, &canceller_spec::ipc_smoothing, value);
    }

    /// A copy with this `ipc_step_scaling`.
    constexpr canceller_spec with_ipc_step_scaling(bool value) const noexcept {
        return detail::with(*this, &canceller_spec::ipc_step_scaling, value);
    }

    /// A copy with this `ipc_freeze_threshold`.
    constexpr canceller_spec with_ipc_freeze_threshold(real value) const noexcept {
        return detail::with(*this, &canceller_spec::ipc_freeze_threshold, value);
    }

    /// A copy with this `transient_freeze_ratio`.
    constexpr canceller_spec with_transient_freeze_ratio(real value) const noexcept {
        return detail::with(*this, &canceller_spec::transient_freeze_ratio, value);
    }
};


/// A canceller's numbers at its block, by its core.
template <typename T, typename Core = kalman>
struct canceller_numbers;


/// A Kalman canceller's numbers, at its block: what its core, its latch and its rescues run.
template <typename T>
struct canceller_numbers<T, kalman> {
    T             transition;          ///< A, in (0, 1]
    T             noise_smoothing;     ///< the near-end spectrum's factor per block, in [0, 1)
    T             initial_uncertainty; ///< the first partition's variance at reset, above 0
    T             uncertainty_decay;   ///< from one partition to the next, in (0, 1]
    T             regularization;      ///< above 0
    T             transient_floor;     ///< 0 or above
    T             novelty_smoothing;   ///< in [0, 1); 0 off
    T             novelty_floor;       ///< in [0, 1]
    T             narrowband_guard;    ///< in [0, 1]; 0 off
    std::uint32_t narrowband_hold;     ///< blocks, at least 1 where the guard is on
    bool          adapt;               ///< whether the filter adapts
    bool          constrained;         ///< the gradient constraint
    T             converge_ratio;      ///< 0 or above
    std::uint32_t converge_hold;       ///< blocks, at least 1
    T             activity_ratio;      ///< 0 or above
    T             rescue_drop_ratio;   ///< 0 or above; 0: no rescue
    std::uint32_t rescue_hold;         ///< blocks, at least 1
    std::uint32_t rescue_cooldown;     ///< blocks
    T             shadow_transition;   ///< in (0, 1]
    T             shadow_ratio;        ///< 0 or above
    std::uint32_t shadow_hold;         ///< blocks, at least 1
};


/// An NLMS canceller's numbers, at its block.
template <typename T>
struct canceller_numbers<T, nlms> {
    bool adapt;                   ///< whether the filter adapts
    bool constrained;             ///< the gradient constraint
    T    step_size;               ///< mu, in (0, 2)
    T    regularization;          ///< above 0
    T    power_smoothing;         ///< each bin's regressor power's factor per block, in [0, 1)
    T    relative_regularization; ///< 0 or above
    T    ipc_smoothing;           ///< the coherence spectra's factor per block, in [0, 1)
    bool ipc_step_scaling;        ///< whether the step is scaled by the IPC squared
    T    ipc_freeze_threshold;    ///< in [0, 1]; 0 off
    T    transient_freeze_ratio;  ///< 0 or above; 0 off
};


namespace detail {

    /// What the compiled designer is asked: a spec's members and the stage's block and
    /// references, in the type it works in, by its core.
    template <typename R, typename Core = kalman>
    struct canceller_request;


    /// The Kalman core's request.
    template <typename R>
    struct canceller_request<R, kalman> {
        R             sample_rate;         ///< hertz
        R             calibration_hop;     ///< seconds
        bool          adapt;               ///< as the spec
        bool          constrained;         ///< as the spec
        R             transition;          ///< as the spec
        R             noise_smoothing;     ///< at the calibration hop
        R             initial_uncertainty; ///< as the spec
        R             uncertainty_decay;   ///< within the band
        R             regularization;      ///< as the spec
        R             transient_floor;     ///< as the spec
        R             novelty_smoothing;   ///< within the band
        R             novelty_floor;       ///< within the band
        R             prior_band_low;      ///< seconds
        R             prior_band_high;     ///< seconds
        R             narrowband_guard;    ///< as the spec
        std::uint32_t narrowband_hold;     ///< calibration hops
        R             converge_ratio;      ///< as the spec
        std::uint32_t converge_hold;       ///< blocks
        R             activity_ratio;      ///< as the spec
        R             rescue_drop_ratio;   ///< as the spec
        std::uint32_t rescue_hold;         ///< calibration hops
        std::uint32_t rescue_cooldown;     ///< calibration hops
        R             shadow_transition;   ///< as the spec
        R             shadow_ratio;        ///< as the spec
        std::uint32_t shadow_hold;         ///< calibration hops
        std::uint32_t block;               ///< the stage's block, frames
        std::uint32_t refs;                ///< its references
    };


    /// The NLMS core's request.
    template <typename R>
    struct canceller_request<R, nlms> {
        R             sample_rate;             ///< hertz
        R             calibration_hop;         ///< seconds
        bool          adapt;                   ///< as the spec
        bool          constrained;             ///< as the spec
        R             step_size;               ///< as the spec
        R             regularization;          ///< as the spec
        R             power_smoothing;         ///< at the calibration hop
        R             relative_regularization; ///< as the spec
        R             ipc_smoothing;           ///< at the calibration hop
        bool          ipc_step_scaling;        ///< as the spec
        R             ipc_freeze_threshold;    ///< as the spec
        R             transient_freeze_ratio;  ///< as the spec
        std::uint32_t block;                   ///< the stage's block, frames
    };

    // The compiled designer (src/canceller_design.cpp), in float and in double, each in its own
    // type throughout: the float one calls the maths library in single precision alone.

    /// The numbers `request` asks for at its block, or the card's status.
    expected<canceller_numbers<float>, status>  canceller_designed(const canceller_request<float>& request) noexcept;
    expected<canceller_numbers<double>, status> canceller_designed(const canceller_request<double>& request) noexcept;
    expected<canceller_numbers<float, nlms>, status>
    canceller_designed(const canceller_request<float, nlms>& request) noexcept;
    expected<canceller_numbers<double, nlms>, status>
    canceller_designed(const canceller_request<double, nlms>& request) noexcept;

    /// Whether a number is finite, without the maths library: a NaN compares false, and
    /// an infinity is past the largest value.
    template <typename T>
    constexpr bool canceller_finite(T x) noexcept {
        return x <= std::numeric_limits<T>::max() && x >= -std::numeric_limits<T>::max();
    }

    /// Whether numbers are a Kalman canceller's over `refs` references: the table's check, and the
    /// last of `make()`'s. Each member in MuTap's domain, and neither the novelty discount nor the
    /// narrowband guard over more than one reference.
    template <typename T>
    constexpr bool canceller_valid(const canceller_numbers<T>& n, std::size_t refs) noexcept {
        const bool finite = canceller_finite(n.transition) && canceller_finite(n.noise_smoothing)
                            && canceller_finite(n.initial_uncertainty) && canceller_finite(n.uncertainty_decay)
                            && canceller_finite(n.regularization) && canceller_finite(n.transient_floor)
                            && canceller_finite(n.novelty_smoothing) && canceller_finite(n.novelty_floor)
                            && canceller_finite(n.narrowband_guard) && canceller_finite(n.converge_ratio)
                            && canceller_finite(n.activity_ratio) && canceller_finite(n.rescue_drop_ratio)
                            && canceller_finite(n.shadow_transition) && canceller_finite(n.shadow_ratio);
        if (!finite) {
            return false;
        }
        const bool core = n.transition > T(0) && n.transition <= T(1) && n.noise_smoothing >= T(0)
                          && n.noise_smoothing < T(1) && n.initial_uncertainty > T(0) && n.uncertainty_decay > T(0)
                          && n.uncertainty_decay <= T(1) && n.regularization > T(0) && n.transient_floor >= T(0)
                          && n.novelty_smoothing >= T(0) && n.novelty_smoothing < T(1) && n.novelty_floor >= T(0)
                          && n.novelty_floor <= T(1) && n.narrowband_guard >= T(0) && n.narrowband_guard <= T(1)
                          && (!(n.narrowband_guard > T(0)) || n.narrowband_hold >= 1u);
        const bool rescue = n.converge_ratio >= T(0) && n.converge_hold >= 1u && n.activity_ratio >= T(0)
                            && n.rescue_drop_ratio >= T(0) && n.rescue_hold >= 1u && n.shadow_transition > T(0)
                            && n.shadow_transition <= T(1) && n.shadow_ratio >= T(0) && n.shadow_hold >= 1u;
        const bool one_reference = refs == 1 || (!(n.novelty_smoothing > T(0)) && !(n.narrowband_guard > T(0)));
        return core && rescue && one_reference;
    }


    /// Whether numbers are an NLMS canceller's: the table's check, and the last of `make()`'s.
    /// Each member in MuTap's domain, at any count of references.
    template <typename T>
    constexpr bool canceller_valid(const canceller_numbers<T, nlms>& n, std::size_t refs) noexcept {
        static_cast<void>(refs);
        const bool finite = canceller_finite(n.step_size) && canceller_finite(n.regularization)
                            && canceller_finite(n.power_smoothing) && canceller_finite(n.relative_regularization)
                            && canceller_finite(n.ipc_smoothing) && canceller_finite(n.ipc_freeze_threshold)
                            && canceller_finite(n.transient_freeze_ratio);
        return finite && n.step_size > T(0) && n.step_size < T(2) && n.regularization > T(0)
               && n.power_smoothing >= T(0) && n.power_smoothing < T(1) && n.relative_regularization >= T(0)
               && n.ipc_smoothing >= T(0) && n.ipc_smoothing < T(1) && n.ipc_freeze_threshold >= T(0)
               && n.ipc_freeze_threshold <= T(1) && n.transient_freeze_ratio >= T(0);
    }

} // namespace detail


/// A canceller's design over `Refs` references and `Mics` microphones in blocks of `Block`
/// frames: made only by `make()` or `from_table()`. The Kalman core or the NLMS core, with no
/// prewhitening and no howl guard.
template <typename S, std::size_t Refs, std::size_t Mics, std::size_t Block, typename Core = kalman,
          typename Prewhitening = no_prewhitening, typename Guard = no_guard>
class canceller_design {
    static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value || std::is_same<S, q31>::value,
                  "catenae: a canceller is float or double; at q31 its contract compiles and its arithmetic does not");
    static_assert(std::is_same<Core, kalman>::value || std::is_same<Core, nlms>::value,
                  "catenae: a canceller's core is the Kalman filter's or NLMS's");
    static_assert(std::is_same<Prewhitening, no_prewhitening>::value, "catenae: a canceller has no prewhitening yet");
    static_assert(std::is_same<Guard, no_guard>::value, "catenae: a canceller has no howl guard yet");
    static_assert(Refs >= 1 && Mics >= 1, "catenae: a canceller has a reference and a microphone at least");

  public:
    using real         = detail::canceller_real_t<S>;                              ///< its numbers' type
    using numbers_type = canceller_numbers<real, Core>;                            ///< the numbers
    using spec_type    = canceller_spec<S, Refs, Mics, Core, Prewhitening, Guard>; ///< what make() takes
    static constexpr std::size_t block = Block;                                    ///< its block, frames

    /// The design `spec` asks for at `Block` frames, or the card's status. Outside the audio
    /// path.
    static expected<canceller_design, status> make(const spec_type& spec) noexcept {
        static_assert(!format_traits<S>::is_fixed_point,
                      "catenae: a fixed-point canceller is not designed: its arithmetic is refused at q31");
        const expected<numbers_type, status> numbers = detail::canceller_designed(request(spec));
        if (!numbers) {
            return unexpected(numbers.error());
        }
        return canceller_design(*numbers);
    }

    /// A design from its numbers, checked: a table that fails does not initialise a constant; at
    /// run time it reaches the handler.
    static constexpr canceller_design from_table(const numbers_type& numbers) noexcept {
        detail::check_always(detail::canceller_valid(numbers, Refs), check::table_rejected);
        return canceller_design(numbers);
    }

    /// The numbers its stage runs.
    constexpr const numbers_type& numbers() const noexcept {
        return m_numbers;
    }

  private:
    constexpr explicit canceller_design(const numbers_type& numbers) noexcept
    : m_numbers(numbers) {}

    /// What the designer is asked for `spec` at this block and these references.
    static auto request(const spec_type& spec) noexcept {
        if constexpr (std::is_same<Core, kalman>::value) {
            return detail::canceller_request<real, kalman>{spec.sample_rate,
                                                           spec.calibration_hop,
                                                           spec.adapt,
                                                           spec.constrained,
                                                           spec.transition,
                                                           spec.noise_smoothing,
                                                           spec.initial_uncertainty,
                                                           spec.uncertainty_decay,
                                                           spec.regularization,
                                                           spec.transient_floor,
                                                           spec.novelty_smoothing,
                                                           spec.novelty_floor,
                                                           spec.prior_band_low,
                                                           spec.prior_band_high,
                                                           spec.narrowband_guard,
                                                           spec.narrowband_hold,
                                                           spec.converge_ratio,
                                                           spec.converge_hold,
                                                           spec.activity_ratio,
                                                           spec.rescue_drop_ratio,
                                                           spec.rescue_hold,
                                                           spec.rescue_cooldown,
                                                           spec.shadow_transition,
                                                           spec.shadow_ratio,
                                                           spec.shadow_hold,
                                                           static_cast<std::uint32_t>(Block),
                                                           static_cast<std::uint32_t>(Refs)};
        }
        else {
            return detail::canceller_request<real, nlms>{spec.sample_rate,
                                                         spec.calibration_hop,
                                                         spec.adapt,
                                                         spec.constrained,
                                                         spec.step_size,
                                                         spec.regularization,
                                                         spec.power_smoothing,
                                                         spec.relative_regularization,
                                                         spec.ipc_smoothing,
                                                         spec.ipc_step_scaling,
                                                         spec.ipc_freeze_threshold,
                                                         spec.transient_freeze_ratio,
                                                         static_cast<std::uint32_t>(Block)};
        }
    }

    numbers_type m_numbers;
};


CATENAE_END_NAMESPACE

#endif // CATENAE_CANCELLER_DESIGN_H
