/// @file canceller_design.h
/// @brief An adaptive canceller's design: the numbers a `canceller` runs, made from a spec in
/// physical units by a designer in the stage's own type, or checked from a table.
///
/// A `canceller_spec` holds what a canceller is asked for at a sample rate: the Kalman core's
/// numbers (Enzner and Vary's frequency-domain Kalman filter, its transition A, the smoothing of
/// the near-end spectrum, the initial uncertainty and its decay over the partitions, the
/// regularization, the transient floor, the novelty discount and the narrowband guard), whether
/// it adapts and whether its gradient is constrained, and the latch and the two rescues that lift
/// its uncertainty when the path it learned is gone. Its numbers are given at a calibration hop,
/// in seconds (MuTap's, 256 frames at 48 kHz), and `make()` rescales them to the stage's block as
/// MuTap's preset does: the near-end smoothing f to f^r and each rescue's and the guard's count n
/// to the larger of its least and floor(n / r), r the block's hop over the calibration hop. The novelty discount and
/// the decay prior apply where the hop is within the spec's prior band, and are off elsewhere.
/// `canceller_spec::echo(rate)` is MuTap's `aec_chain_preset` at that rate, in `float` with the
/// narrowband guard. The designer works in the stage's type, so a `float` design is made without
/// one operation in `double`, and the maths library's `pow` in that type can move a factor's last
/// bits from one target to another: pins are taken over designs given as tables. `from_table()`
/// checks numbers already made: a table that fails does not initialise a constant, and at run
/// time reaches `check::table_rejected`.
///
/// | Contract  |                                                                                                  |
/// |-----------|--------------------------------------------------------------------------------------------------|
/// | A design  | `canceller_design<S, Refs, Mics, Block>`, the Kalman core alone, made by `make()` or from a table |
/// | Spec      | a rate, a calibration hop and a prior band in seconds; factors and counts at the calibration hop |
/// | Rescaled  | the near-end smoothing f to f^r, a count n to max(least, floor(n / r)), r the hops' ratio       |
/// | Least     | 8 blocks of narrowband hold, 4 of rescue hold, 16 of cooldown, 6 of shadow hold                   |
/// | Refuses   | `invalid_argument`: a NaN, an infinity, a rate or a calibration hop not above 0;                 |
/// |           | `out_of_range`: a number outside MuTap's domain, a count past 2^32 - 1;                          |
/// |           | `unsupported`: the novelty discount or the narrowband guard at more than one reference           |
/// | Table     | `from_table()`, checked as `make()`'s result is; `check::table_rejected`                          |
/// | Formats   | float and double; at q31 the type compiles and `make()` does not                                 |
/// | Cost      | `make()` runs on the caller's stack, outside the audio path: one `pow` in the stage's type       |
/// | Limits    | in `float`, within 10 ulps of MuTap's preset, made in `double` and rounded, and counts within 1  |
///
/// Its requirements, @reqref{CAT-CANCELLER-DESIGN-001} to @reqref{CAT-CANCELLER-DESIGN-007}, are in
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
/// factors and counts at the calibration hop. `echo(rate)` is MuTap's echo preset.
template <typename S, std::size_t Refs, std::size_t Mics, typename Core = kalman,
          typename Prewhitening = no_prewhitening, typename Guard = no_guard>
struct canceller_spec {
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


/// A Kalman canceller's numbers, at its block: what its core, its latch and its rescues run.
template <typename T>
struct canceller_numbers {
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


namespace detail {

    /// What the compiled designer is asked: a spec's members and the stage's block and
    /// references, in the type it works in.
    template <typename R>
    struct canceller_request {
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

    // The compiled designer (src/canceller_design.cpp), in float and in double, each in its own
    // type throughout: the float one calls the maths library in single precision alone.

    /// The numbers `request` asks for at its block, or the card's status.
    expected<canceller_numbers<float>, status>  canceller_designed(const canceller_request<float>& request) noexcept;
    expected<canceller_numbers<double>, status> canceller_designed(const canceller_request<double>& request) noexcept;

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

} // namespace detail


/// A canceller's design over `Refs` references and `Mics` microphones in blocks of `Block`
/// frames: made only by `make()` or `from_table()`. The Kalman core, with no prewhitening and no
/// howl guard.
template <typename S, std::size_t Refs, std::size_t Mics, std::size_t Block, typename Core = kalman,
          typename Prewhitening = no_prewhitening, typename Guard = no_guard>
class canceller_design {
    static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value || std::is_same<S, q31>::value,
                  "catenae: a canceller is float or double; at q31 its contract compiles and its arithmetic does not");
    static_assert(std::is_same<Core, kalman>::value, "catenae: a canceller's core is the Kalman filter's");
    static_assert(std::is_same<Prewhitening, no_prewhitening>::value, "catenae: a canceller has no prewhitening yet");
    static_assert(std::is_same<Guard, no_guard>::value, "catenae: a canceller has no howl guard yet");
    static_assert(Refs >= 1 && Mics >= 1, "catenae: a canceller has a reference and a microphone at least");

  public:
    using real         = detail::canceller_real_t<S>;                              ///< its numbers' type
    using numbers_type = canceller_numbers<real>;                                  ///< the numbers
    using spec_type    = canceller_spec<S, Refs, Mics, Core, Prewhitening, Guard>; ///< what make() takes
    static constexpr std::size_t block = Block;                                    ///< its block, frames

    /// The design `spec` asks for at `Block` frames, or the card's status. Outside the audio
    /// path.
    static expected<canceller_design, status> make(const spec_type& spec) noexcept {
        static_assert(!format_traits<S>::is_fixed_point,
                      "catenae: a fixed-point canceller is not designed: its arithmetic is refused at q31");
        const detail::canceller_request<real> request = {spec.sample_rate,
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
        const expected<numbers_type, status>  numbers = detail::canceller_designed(request);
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

    numbers_type m_numbers;
};


CATENAE_END_NAMESPACE

#endif // CATENAE_CANCELLER_DESIGN_H
