/// @file canceller_design.h
/// @brief An adaptive canceller's design: the numbers a `canceller` runs, made from a spec in
/// physical units by a designer in the stage's own type, or checked from a table.
///
/// A `canceller_spec` holds what a canceller is asked for at a sample rate, by its core. The Kalman
/// core's (`kalman`): Enzner and Vary's frequency-domain Kalman filter, its transition A, the
/// smoothing of the near-end spectrum, the initial uncertainty and its decay over the partitions,
/// the regularization, the transient floor, the novelty discount and the narrowband guard, and the
/// latch and the two rescues that lift its uncertainty when the path it learned is gone. The NLMS
/// core's (`nlms`): Soo and Pang's multidelay filter's normalized step, its two regularizations,
/// the smoothing of each bin's regressor power, and its control, the IPC of Gil-Cacho, van
/// Waterschoot, Moonen and Jensen, which can scale the step and below a threshold holds it, and a
/// transient gate. The coupled Kalman core (`coupled_kalman`) takes the Kalman core's spec and
/// numbers, which its designer makes and checks as the Kalman core's. Each says whether it adapts
/// and whether its gradient is constrained. Its smoothings and counts are given at a calibration
/// hop, in seconds, and `from_spec()` rescales them to the stage's hop as MuTap's preset does: a
/// factor f to f^r and a count n to the larger of its least and floor(n / r), r the hop in seconds
/// over the calibration hop; in `float`, whose r can stand above `double`'s, a quotient within 64
/// units in its last place below a whole number is that number. The Kalman core's novelty discount
/// and decay prior apply where the hop is within the spec's prior band. A prewhitened spec holds
/// its policy's `prewhitening_spec`: an order, a ridge and a window in seconds, and the speech
/// cascade's pitch range in hertz or the warped predictor's warping, which `from_spec()` takes to
/// frames at the rate and the hop. A guarded spec (the Kalman core's) holds its guard's
/// `howl_guard_spec`, which `from_spec()` takes to the guard at the rate and the hop; the loop
/// period its detector reads is the loop's to write, by `with_loop_period()`. `echo(rate)` is
/// MuTap's `aec_chain_preset`; `feedback(rate, hop)` its `pem_afc_preset`, the core at its defaults
/// per hop at every geometry; the NLMS core's `defaults(rate)` its configuration's. The designer
/// works in the stage's type, so a `float` design is made without one operation in `double`, and
/// the maths library's `pow` in that type can move a factor's last bits between targets: pins are
/// taken over designs given as tables. `from_table()` checks numbers already made, a table that
/// fails initialising no constant and at run time reaching `check::table_rejected`.
///
/// | Contract    |                                                                                                  |
/// |-------------|--------------------------------------------------------------------------------------------------|
/// | A design    | `canceller_design<S, Refs, Mics, Hop, Core, Prewhitening, Guard>`, any core, either              |
/// |             | prewhitened, `kalman`'s with a howl guard or none; `coupled_kalman`'s numbers `kalman`'s         |
/// | Spec        | a rate, a calibration hop and a prior band in seconds; factors and counts at the calibration hop |
/// | Rescaled    | the near-end, regressor and coherence smoothings f to f^r, a count n to max(least, floor(n / r)) |
/// |             | or in `float` to the whole number n / r lies within 64 ulps below                                |
/// | Least       | 8 hops of narrowband hold, 4 of rescue hold, 16 of cooldown, 6 of shadow hold                    |
/// | Prewhitened | lags the rate over the pitch, rounded; the window its seconds in hops, up, two at least          |
/// | Refuses     | `invalid_argument`: a NaN, an infinity, a rate, a hop, a window or a pitch not above 0;          |
/// |             | `out_of_range`: a number outside MuTap's domain, a count past 2^32 - 1, a prewhitening past its  |
/// |             | policy's storage or a window under two lags; `unsupported`: a rescue with prewhitening or with a |
/// |             | howl guard; and what the guard's `from_spec()` refuses                                           |
/// | Table       | `from_table()`, checked as `from_spec()`'s result is, a guarded design's with its guard;         |
/// |             | `check::table_rejected`                                                                          |
/// | Formats     | float and double; at q31 the type compiles and `from_spec()` does not                            |
/// | Cost        | `from_spec()` on the caller's stack, outside the audio path: a `pow` per smoothing, in its type  |
/// | Limits      | in `float`, within 10 ulps of MuTap's preset, made in `double` and rounded, and counts MuTap's;  |
/// |             | the feedback preset's identification the same at 44.1 and 48 kHz and lower at 96, as measured    |
///
/// Its requirements, @reqref{CAT-CANCELLER-DESIGN-001} to @reqref{CAT-CANCELLER-DESIGN-017}, are in
/// `requirements/canceller_design.sdoc`, its limits @reqref{CAT-CANCELLER-DESIGN-007} and
/// @reqref{CAT-CANCELLER-DESIGN-014}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_CANCELLER_DESIGN_H
#define CATENAE_CANCELLER_DESIGN_H

#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>

#include "catenae/check.h"
#include "catenae/expected.h"
#include "catenae/namespace.h"
#include "catenae/sample_format.h"
#include "catenae/with.h"

CATENAE_BEGIN_NAMESPACE


/// The Kalman core: a diagonal frequency-domain Kalman filter, its gain from each bin's
/// uncertainty, with no step size.
struct kalman {};

/// The coupled Kalman core: the Kalman core with each partition's covariance coupled between two
/// references in each bin, so that each reference's gain takes the other's into account. Its
/// spec, numbers and designer are `kalman`'s; at one reference it is `kalman`.
struct coupled_kalman {};

/// The NLMS core: a normalized step in each bin, controlled by the IPC and a transient gate.
struct nlms {};

/// No prewhitening: the core adapts on the signals as they are.
struct no_prewhitening {};

/// Prewhitening by a plain linear predictor of up to `Order` coefficients, fitted each hop to a
/// window of up to `Window` frames of the residual: MuTap's `lpc_predictor`.
template <typename S, std::size_t Order, std::size_t Window>
struct lpc_prewhitening {};

/// The speech cascade: the plain predictor, then a long-term predictor of one tap at a pitch lag
/// of up to `MaxLag` frames: MuTap's `speech_predictor`, its default for feedback.
template <typename S, std::size_t Order, std::size_t MaxLag, std::size_t Window>
struct speech_prewhitening {};

/// A predictor over a chain of `Order` first-order allpass sections, its resolution warped toward
/// the low frequencies: MuTap's `warped_lpc_predictor`, for music.
template <typename S, std::size_t Order, std::size_t Window>
struct warped_prewhitening {};

/// No howl guard.
struct no_guard {};


namespace detail {

    /// Whether a core is a Kalman core, `kalman` or `coupled_kalman`: the two differ in their
    /// state and their update alone.
    template <typename Core>
    struct canceller_is_kalman : std::false_type {};

    template <>
    struct canceller_is_kalman<kalman> : std::true_type {};

    template <>
    struct canceller_is_kalman<coupled_kalman> : std::true_type {};

    /// The core whose spec, numbers and request a core takes: `kalman`'s for either Kalman core.
    template <typename Core>
    struct canceller_spec_core {
        using type = Core;
    };

    template <>
    struct canceller_spec_core<coupled_kalman> {
        using type = kalman;
    };

    /// What a canceller's designer works in and its numbers are held in: double for a double
    /// stage, float for every other.
    template <typename S>
    using canceller_real_t = std::conditional_t<std::is_same<S, double>::value, double, float>;

    /// A howl guard's spec in a canceller's spec, and whether there is one: a `howl_guard`'s, or
    /// nothing.
    template <typename Guard>
    struct canceller_guard_traits {
        using spec                                 = typename Guard::spec_type; ///< its spec
        static constexpr bool        k_guarded     = true;                      ///< it has one
        static constexpr std::size_t k_microphones = Guard::microphones;        ///< the microphones it guards

        /// Its spec's defaults.
        static constexpr spec defaults() noexcept {
            return spec::defaults();
        }

        /// Its spec's feedback preset at `rate` and hops of `hop` frames.
        template <typename T>
        static constexpr spec feedback(T rate, std::size_t hop) noexcept {
            return spec::feedback(rate, hop);
        }
    };

    template <>
    struct canceller_guard_traits<no_guard> {
        using spec                                 = no_guard;
        static constexpr bool        k_guarded     = false;
        static constexpr std::size_t k_microphones = 0;

        static constexpr no_guard defaults() noexcept {
            return {};
        }

        template <typename T>
        static constexpr no_guard feedback(T /*rate*/, std::size_t /*hop*/) noexcept {
            return {};
        }
    };

    /// What a design holds of its guard: the guard, or nothing, as an empty base.
    template <typename Guard>
    struct canceller_guard_part {
        Guard guard; ///< the howl guard's configuration
    };

    template <>
    struct canceller_guard_part<no_guard> {};

    /// Which predictor a prewhitening policy runs.
    enum class prewhitening_kind : std::uint8_t {
        none,   ///< no prewhitening
        lpc,    ///< the plain predictor
        speech, ///< the plain predictor and the pitch tap
        warped, ///< the warped predictor
    };

    /// A prewhitening policy's kind, its format and its storage: the largest order, the longest
    /// pitch lag and the longest window, in frames.
    template <typename Prewhitening>
    struct prewhitening_traits;

    template <>
    struct prewhitening_traits<no_prewhitening> {
        using sample                                 = void;
        static constexpr prewhitening_kind k_kind    = prewhitening_kind::none;
        static constexpr std::size_t       k_order   = 0;
        static constexpr std::size_t       k_max_lag = 0;
        static constexpr std::size_t       k_window  = 0;
    };

    template <typename S, std::size_t Order, std::size_t Window>
    struct prewhitening_traits<lpc_prewhitening<S, Order, Window>> {
        using sample                                 = S;
        static constexpr prewhitening_kind k_kind    = prewhitening_kind::lpc;
        static constexpr std::size_t       k_order   = Order;
        static constexpr std::size_t       k_max_lag = 0;
        static constexpr std::size_t       k_window  = Window;
    };

    template <typename S, std::size_t Order, std::size_t MaxLag, std::size_t Window>
    struct prewhitening_traits<speech_prewhitening<S, Order, MaxLag, Window>> {
        using sample                                 = S;
        static constexpr prewhitening_kind k_kind    = prewhitening_kind::speech;
        static constexpr std::size_t       k_order   = Order;
        static constexpr std::size_t       k_max_lag = MaxLag;
        static constexpr std::size_t       k_window  = Window;
    };

    template <typename S, std::size_t Order, std::size_t Window>
    struct prewhitening_traits<warped_prewhitening<S, Order, Window>> {
        using sample                                 = S;
        static constexpr prewhitening_kind k_kind    = prewhitening_kind::warped;
        static constexpr std::size_t       k_order   = Order;
        static constexpr std::size_t       k_max_lag = 0;
        static constexpr std::size_t       k_window  = Window;
    };

    /// MuTap's default order, or the policy's largest where it is less.
    constexpr std::uint32_t prewhitening_default_order(std::size_t order) noexcept {
        return order < 16 ? static_cast<std::uint32_t>(order) : 16u;
    }

} // namespace detail


/// What a canceller's prewhitening is designed from, by its policy; empty without one.
template <typename Prewhitening>
struct prewhitening_spec;


/// No prewhitening's spec: nothing.
template <>
struct prewhitening_spec<no_prewhitening> {
    /// Nothing.
    static constexpr prewhitening_spec defaults() noexcept {
        return prewhitening_spec{};
    }
};


/// The plain predictor's spec.
template <typename S, std::size_t Order, std::size_t Window>
struct prewhitening_spec<lpc_prewhitening<S, Order, Window>> {
    using real = detail::canceller_real_t<S>; ///< the type the designer works in

    std::uint32_t order;  ///< the predictor's order, 1 to `Order`
    real          ridge;  ///< r[0] raised by this fraction, above 0: a floor under the prediction gain
    real          window; ///< seconds of residual each fit reads, rounded up to whole hops, two at least

    /// MuTap's: order 16 (or `Order` where it is less), a ridge of 1e-4 and 1,024 frames at 48 kHz.
    static constexpr prewhitening_spec defaults() noexcept {
        return {detail::prewhitening_default_order(Order), real(1e-4), real(1024) / real(48000)};
    }

    /// A copy with this `order`.
    constexpr prewhitening_spec with_order(std::uint32_t value) const noexcept {
        return with(*this, &prewhitening_spec::order, value);
    }

    /// A copy with this `ridge`.
    constexpr prewhitening_spec with_ridge(real value) const noexcept {
        return with(*this, &prewhitening_spec::ridge, value);
    }

    /// A copy with this `window`.
    constexpr prewhitening_spec with_window(real value) const noexcept {
        return with(*this, &prewhitening_spec::window, value);
    }
};


/// The speech cascade's spec: the plain predictor's, and the pitch search's range in hertz.
template <typename S, std::size_t Order, std::size_t MaxLag, std::size_t Window>
struct prewhitening_spec<speech_prewhitening<S, Order, MaxLag, Window>> {
    using real = detail::canceller_real_t<S>; ///< the type the designer works in

    std::uint32_t order;         ///< the plain predictor's order, 1 to `Order`
    real          ridge;         ///< r[0] raised by this fraction, above 0
    real          window;        ///< seconds of residual each fit reads, rounded up to whole hops, two at least
    real          lowest_pitch;  ///< hertz: the longest lag is the rate over it, rounded, at most `MaxLag`
    real          highest_pitch; ///< hertz: the shortest lag likewise, 1 at least and below the longest
    real          largest_gain;  ///< the pitch tap's gain held within it, in (0, 1)
    real          voicing;       ///< the normalized correlation past which the tap is on

    /// MuTap's: the plain predictor's defaults, the pitch from 120 to 1,500 Hz, a gain within 0.9
    /// and a voicing of 0.3.
    static constexpr prewhitening_spec defaults() noexcept {
        return {detail::prewhitening_default_order(Order),
                real(1e-4),
                real(1024) / real(48000),
                real(120),
                real(1500),
                real(0.9),
                real(0.3)};
    }

    /// A copy with this `order`.
    constexpr prewhitening_spec with_order(std::uint32_t value) const noexcept {
        return with(*this, &prewhitening_spec::order, value);
    }

    /// A copy with this `ridge`.
    constexpr prewhitening_spec with_ridge(real value) const noexcept {
        return with(*this, &prewhitening_spec::ridge, value);
    }

    /// A copy with this `window`.
    constexpr prewhitening_spec with_window(real value) const noexcept {
        return with(*this, &prewhitening_spec::window, value);
    }

    /// A copy with this `lowest_pitch`.
    constexpr prewhitening_spec with_lowest_pitch(real value) const noexcept {
        return with(*this, &prewhitening_spec::lowest_pitch, value);
    }

    /// A copy with this `highest_pitch`.
    constexpr prewhitening_spec with_highest_pitch(real value) const noexcept {
        return with(*this, &prewhitening_spec::highest_pitch, value);
    }

    /// A copy with this `largest_gain`.
    constexpr prewhitening_spec with_largest_gain(real value) const noexcept {
        return with(*this, &prewhitening_spec::largest_gain, value);
    }

    /// A copy with this `voicing`.
    constexpr prewhitening_spec with_voicing(real value) const noexcept {
        return with(*this, &prewhitening_spec::voicing, value);
    }
};


/// The warped predictor's spec: the plain predictor's, and the warping.
template <typename S, std::size_t Order, std::size_t Window>
struct prewhitening_spec<warped_prewhitening<S, Order, Window>> {
    using real = detail::canceller_real_t<S>; ///< the type the designer works in

    std::uint32_t order;   ///< the predictor's order, 1 to `Order`
    real          ridge;   ///< r[0] raised by this fraction, above 0
    real          window;  ///< seconds of residual each fit reads, rounded up to whole hops, two at least
    real          warping; ///< each allpass section's coefficient, in (-1, 1); 0 is the plain predictor

    /// MuTap's: the plain predictor's defaults and a warping of 0.5, not rescaled with the rate.
    static constexpr prewhitening_spec defaults() noexcept {
        return {detail::prewhitening_default_order(Order), real(1e-4), real(1024) / real(48000), real(0.5)};
    }

    /// A copy with this `order`.
    constexpr prewhitening_spec with_order(std::uint32_t value) const noexcept {
        return with(*this, &prewhitening_spec::order, value);
    }

    /// A copy with this `ridge`.
    constexpr prewhitening_spec with_ridge(real value) const noexcept {
        return with(*this, &prewhitening_spec::ridge, value);
    }

    /// A copy with this `window`.
    constexpr prewhitening_spec with_window(real value) const noexcept {
        return with(*this, &prewhitening_spec::window, value);
    }

    /// A copy with this `warping`.
    constexpr prewhitening_spec with_warping(real value) const noexcept {
        return with(*this, &prewhitening_spec::warping, value);
    }
};


/// A prewhitened canceller's prewhitening numbers, in frames, every policy's in one form: a field
/// its policy does not read is 0.
template <typename T>
struct prewhitening_numbers {
    std::uint32_t order;        ///< the predictor's order
    T             ridge;        ///< r[0]'s raise, above 0
    std::uint32_t window;       ///< frames of residual each fit reads, whole hops, two at least
    std::uint32_t shortest_lag; ///< speech: the pitch search's shortest lag, frames
    std::uint32_t longest_lag;  ///< speech: its longest
    T             largest_gain; ///< speech: the pitch tap's gain held within it
    T             voicing;      ///< speech: the normalized correlation past which the tap is on
    T             warping;      ///< warped: each section's coefficient
};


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
    bool          constrained;         ///< the gradient constraint: each partition held to Hop taps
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
    std::uint32_t converge_hold;       ///< hops it waits there, not rescaled
    real          activity_ratio;      ///< a reference hop's power over its floor that is receive
    real          rescue_drop_ratio;   ///< a rescue at an explained ratio above its inverse; 0: no rescue
    std::uint32_t rescue_hold;         ///< calibration hops of it before a lift
    std::uint32_t rescue_cooldown;     ///< calibration hops after a lift in which neither rescue counts
    real          shadow_transition;   ///< the shadow's A, in (0, 1]
    real          shadow_ratio;        ///< the main residual's power over the shadow's that counts
    std::uint32_t shadow_hold;         ///< calibration hops of it before a lift
    prewhitening_spec<Prewhitening>                      prewhitening; ///< the prewhitening's, where it has one
    typename detail::canceller_guard_traits<Guard>::spec guard;        ///< the howl guard's, where it has one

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
        spec.prewhitening        = prewhitening_spec<Prewhitening>::defaults();
        spec.guard               = detail::canceller_guard_traits<Guard>::defaults();
        return spec;
    }

    /// MuTap's feedback preset at `rate` for a stage of `hop` frames (`pem_afc_preset` on the
    /// Kalman core): the core at its defaults per hop, as MuTap's preset leaves them at every
    /// geometry, so the calibration hop is the stage's hop: A 0.9995, the near-end spectrum smoothed by
    /// 0.9, an initial uncertainty of 1 in every partition, no novelty discount, narrowband guard
    /// or rescue; the prewhitening at its defaults; a howl guard at MuTap's guard preset, its
    /// detector's geometry fitted to the rate and the hop (`howl_guard_spec::feedback`).
    static constexpr canceller_spec feedback(real rate, std::size_t hop) noexcept {
        canceller_spec spec{};
        spec.sample_rate         = rate;
        spec.calibration_hop     = static_cast<real>(hop) / rate;
        spec.adapt               = true;
        spec.constrained         = true;
        spec.transition          = real(0.9995);
        spec.noise_smoothing     = real(0.9);
        spec.initial_uncertainty = real(1);
        spec.uncertainty_decay   = real(1);
        spec.regularization      = real(1e-12);
        spec.transient_floor     = real(0);
        spec.novelty_smoothing   = real(0);
        spec.novelty_floor       = real(0);
        spec.prior_band_low      = real(0.006);
        spec.prior_band_high     = real(0.012);
        spec.narrowband_guard    = real(0);
        spec.narrowband_hold     = 187;
        spec.converge_ratio      = real(0.9);
        spec.converge_hold       = 20;
        spec.activity_ratio      = real(16);
        spec.rescue_drop_ratio   = real(0);
        spec.rescue_hold         = 24;
        spec.rescue_cooldown     = 375;
        spec.shadow_transition   = real(0.999);
        spec.shadow_ratio        = real(2);
        spec.shadow_hold         = 56;
        spec.prewhitening        = prewhitening_spec<Prewhitening>::defaults();
        spec.guard               = detail::canceller_guard_traits<Guard>::feedback(rate, hop);
        return spec;
    }

    /// A copy with this `sample_rate`.
    constexpr canceller_spec with_sample_rate(real value) const noexcept {
        return with(*this, &canceller_spec::sample_rate, value);
    }

    /// A copy with this `calibration_hop`.
    constexpr canceller_spec with_calibration_hop(real value) const noexcept {
        return with(*this, &canceller_spec::calibration_hop, value);
    }

    /// A copy with this `adapt`.
    constexpr canceller_spec with_adapt(bool value) const noexcept {
        return with(*this, &canceller_spec::adapt, value);
    }

    /// A copy with this `constrained`.
    constexpr canceller_spec with_constrained(bool value) const noexcept {
        return with(*this, &canceller_spec::constrained, value);
    }

    /// A copy with this `transition`.
    constexpr canceller_spec with_transition(real value) const noexcept {
        return with(*this, &canceller_spec::transition, value);
    }

    /// A copy with this `noise_smoothing`.
    constexpr canceller_spec with_noise_smoothing(real value) const noexcept {
        return with(*this, &canceller_spec::noise_smoothing, value);
    }

    /// A copy with this `initial_uncertainty`.
    constexpr canceller_spec with_initial_uncertainty(real value) const noexcept {
        return with(*this, &canceller_spec::initial_uncertainty, value);
    }

    /// A copy with this `uncertainty_decay`.
    constexpr canceller_spec with_uncertainty_decay(real value) const noexcept {
        return with(*this, &canceller_spec::uncertainty_decay, value);
    }

    /// A copy with this `regularization`.
    constexpr canceller_spec with_regularization(real value) const noexcept {
        return with(*this, &canceller_spec::regularization, value);
    }

    /// A copy with this `transient_floor`.
    constexpr canceller_spec with_transient_floor(real value) const noexcept {
        return with(*this, &canceller_spec::transient_floor, value);
    }

    /// A copy with this `novelty_smoothing`.
    constexpr canceller_spec with_novelty_smoothing(real value) const noexcept {
        return with(*this, &canceller_spec::novelty_smoothing, value);
    }

    /// A copy with this `novelty_floor`.
    constexpr canceller_spec with_novelty_floor(real value) const noexcept {
        return with(*this, &canceller_spec::novelty_floor, value);
    }

    /// A copy with this `prior_band_low`.
    constexpr canceller_spec with_prior_band_low(real value) const noexcept {
        return with(*this, &canceller_spec::prior_band_low, value);
    }

    /// A copy with this `prior_band_high`.
    constexpr canceller_spec with_prior_band_high(real value) const noexcept {
        return with(*this, &canceller_spec::prior_band_high, value);
    }

    /// A copy with this `narrowband_guard`.
    constexpr canceller_spec with_narrowband_guard(real value) const noexcept {
        return with(*this, &canceller_spec::narrowband_guard, value);
    }

    /// A copy with this `narrowband_hold`.
    constexpr canceller_spec with_narrowband_hold(std::uint32_t value) const noexcept {
        return with(*this, &canceller_spec::narrowband_hold, value);
    }

    /// A copy with this `converge_ratio`.
    constexpr canceller_spec with_converge_ratio(real value) const noexcept {
        return with(*this, &canceller_spec::converge_ratio, value);
    }

    /// A copy with this `converge_hold`.
    constexpr canceller_spec with_converge_hold(std::uint32_t value) const noexcept {
        return with(*this, &canceller_spec::converge_hold, value);
    }

    /// A copy with this `activity_ratio`.
    constexpr canceller_spec with_activity_ratio(real value) const noexcept {
        return with(*this, &canceller_spec::activity_ratio, value);
    }

    /// A copy with this `rescue_drop_ratio`.
    constexpr canceller_spec with_rescue_drop_ratio(real value) const noexcept {
        return with(*this, &canceller_spec::rescue_drop_ratio, value);
    }

    /// A copy with this `rescue_hold`.
    constexpr canceller_spec with_rescue_hold(std::uint32_t value) const noexcept {
        return with(*this, &canceller_spec::rescue_hold, value);
    }

    /// A copy with this `rescue_cooldown`.
    constexpr canceller_spec with_rescue_cooldown(std::uint32_t value) const noexcept {
        return with(*this, &canceller_spec::rescue_cooldown, value);
    }

    /// A copy with this `shadow_transition`.
    constexpr canceller_spec with_shadow_transition(real value) const noexcept {
        return with(*this, &canceller_spec::shadow_transition, value);
    }

    /// A copy with this `shadow_ratio`.
    constexpr canceller_spec with_shadow_ratio(real value) const noexcept {
        return with(*this, &canceller_spec::shadow_ratio, value);
    }

    /// A copy with this `shadow_hold`.
    constexpr canceller_spec with_shadow_hold(std::uint32_t value) const noexcept {
        return with(*this, &canceller_spec::shadow_hold, value);
    }

    /// A copy with this `prewhitening`.
    constexpr canceller_spec with_prewhitening(const prewhitening_spec<Prewhitening>& value) const noexcept {
        return with(*this, &canceller_spec::prewhitening, value);
    }

    /// A copy with this `guard`.
    constexpr canceller_spec
    with_guard(const typename detail::canceller_guard_traits<Guard>::spec& value) const noexcept {
        return with(*this, &canceller_spec::guard, value);
    }
};


/// The NLMS core's spec. `defaults(rate)` is MuTap's NLMS configuration's defaults.
template <typename S, std::size_t Refs, std::size_t Mics, typename Prewhitening, typename Guard>
struct canceller_spec<S, Refs, Mics, nlms, Prewhitening, Guard> {
    using real = detail::canceller_real_t<S>; ///< the type the designer works in

    real sample_rate;             ///< hertz, above 0
    real calibration_hop;         ///< seconds: the hop the two smoothings below are given at
    bool adapt;                   ///< whether the filter adapts; if not, it cancels with what it holds
    bool constrained;             ///< the gradient constraint: each partition held to Hop taps
    real step_size;               ///< mu, in (0, 2)
    real regularization;          ///< added to every normalizer, above 0: a floor for silence
    real power_smoothing;         ///< each bin's regressor power's factor per calibration hop, in [0, 1)
    real relative_regularization; ///< the fraction of the mean power added to every normalizer, 0 or above
    real ipc_smoothing;           ///< the coherence spectra's factor per calibration hop, in [0, 1)
    bool ipc_step_scaling;        ///< whether the step is scaled by the IPC squared
    real ipc_freeze_threshold;    ///< the IPC below which the filter holds, in [0, 1]; 0 off
    real transient_freeze_ratio;  ///< an error hop's power over its smoothed power that holds; 0 off
    prewhitening_spec<Prewhitening> prewhitening; ///< the prewhitening's, where it has one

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
        spec.prewhitening            = prewhitening_spec<Prewhitening>::defaults();
        return spec;
    }

    /// MuTap's feedback preset at `rate` for a stage of `hop` frames (`pem_afc_preset` on the
    /// NLMS core): the defaults above per hop, as MuTap's preset leaves them at every geometry,
    /// so the calibration hop is the stage's hop.
    static constexpr canceller_spec feedback(real rate, std::size_t hop) noexcept {
        return defaults(rate).with_calibration_hop(static_cast<real>(hop) / rate);
    }

    /// A copy with this `sample_rate`.
    constexpr canceller_spec with_sample_rate(real value) const noexcept {
        return with(*this, &canceller_spec::sample_rate, value);
    }

    /// A copy with this `calibration_hop`.
    constexpr canceller_spec with_calibration_hop(real value) const noexcept {
        return with(*this, &canceller_spec::calibration_hop, value);
    }

    /// A copy with this `adapt`.
    constexpr canceller_spec with_adapt(bool value) const noexcept {
        return with(*this, &canceller_spec::adapt, value);
    }

    /// A copy with this `constrained`.
    constexpr canceller_spec with_constrained(bool value) const noexcept {
        return with(*this, &canceller_spec::constrained, value);
    }

    /// A copy with this `step_size`.
    constexpr canceller_spec with_step_size(real value) const noexcept {
        return with(*this, &canceller_spec::step_size, value);
    }

    /// A copy with this `regularization`.
    constexpr canceller_spec with_regularization(real value) const noexcept {
        return with(*this, &canceller_spec::regularization, value);
    }

    /// A copy with this `power_smoothing`.
    constexpr canceller_spec with_power_smoothing(real value) const noexcept {
        return with(*this, &canceller_spec::power_smoothing, value);
    }

    /// A copy with this `relative_regularization`.
    constexpr canceller_spec with_relative_regularization(real value) const noexcept {
        return with(*this, &canceller_spec::relative_regularization, value);
    }

    /// A copy with this `ipc_smoothing`.
    constexpr canceller_spec with_ipc_smoothing(real value) const noexcept {
        return with(*this, &canceller_spec::ipc_smoothing, value);
    }

    /// A copy with this `ipc_step_scaling`.
    constexpr canceller_spec with_ipc_step_scaling(bool value) const noexcept {
        return with(*this, &canceller_spec::ipc_step_scaling, value);
    }

    /// A copy with this `ipc_freeze_threshold`.
    constexpr canceller_spec with_ipc_freeze_threshold(real value) const noexcept {
        return with(*this, &canceller_spec::ipc_freeze_threshold, value);
    }

    /// A copy with this `transient_freeze_ratio`.
    constexpr canceller_spec with_transient_freeze_ratio(real value) const noexcept {
        return with(*this, &canceller_spec::transient_freeze_ratio, value);
    }

    /// A copy with this `prewhitening`.
    constexpr canceller_spec with_prewhitening(const prewhitening_spec<Prewhitening>& value) const noexcept {
        return with(*this, &canceller_spec::prewhitening, value);
    }
};


/// A canceller's numbers at its hop, by its core.
template <typename T, typename Core = kalman>
struct canceller_numbers;


/// A Kalman canceller's numbers, at its hop: what its core, its latch and its rescues run.
template <typename T>
struct canceller_numbers<T, kalman> {
    T             transition;          ///< A, in (0, 1]
    T             noise_smoothing;     ///< the near-end spectrum's factor per hop, in [0, 1)
    T             initial_uncertainty; ///< the first partition's variance at reset, above 0
    T             uncertainty_decay;   ///< from one partition to the next, in (0, 1]
    T             regularization;      ///< above 0
    T             transient_floor;     ///< 0 or above
    T             novelty_smoothing;   ///< in [0, 1); 0 off
    T             novelty_floor;       ///< in [0, 1]
    T             narrowband_guard;    ///< in [0, 1]; 0 off
    std::uint32_t narrowband_hold;     ///< hops, at least 1 where the guard is on
    bool          adapt;               ///< whether the filter adapts
    bool          constrained;         ///< the gradient constraint
    T             converge_ratio;      ///< 0 or above
    std::uint32_t converge_hold;       ///< hops, at least 1
    T             activity_ratio;      ///< 0 or above
    T             rescue_drop_ratio;   ///< 0 or above; 0: no rescue
    std::uint32_t rescue_hold;         ///< hops, at least 1
    std::uint32_t rescue_cooldown;     ///< hops
    T             shadow_transition;   ///< in (0, 1]
    T             shadow_ratio;        ///< 0 or above
    std::uint32_t shadow_hold;         ///< hops, at least 1
};


/// An NLMS canceller's numbers, at its hop.
template <typename T>
struct canceller_numbers<T, nlms> {
    bool adapt;                   ///< whether the filter adapts
    bool constrained;             ///< the gradient constraint
    T    step_size;               ///< mu, in (0, 2)
    T    regularization;          ///< above 0
    T    power_smoothing;         ///< each bin's regressor power's factor per hop, in [0, 1)
    T    relative_regularization; ///< 0 or above
    T    ipc_smoothing;           ///< the coherence spectra's factor per hop, in [0, 1)
    bool ipc_step_scaling;        ///< whether the step is scaled by the IPC squared
    T    ipc_freeze_threshold;    ///< in [0, 1]; 0 off
    T    transient_freeze_ratio;  ///< 0 or above; 0 off
};


namespace detail {

    /// What the compiled designer is asked: a spec's members and the stage's hop and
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
        std::uint32_t converge_hold;       ///< hops
        R             activity_ratio;      ///< as the spec
        R             rescue_drop_ratio;   ///< as the spec
        std::uint32_t rescue_hold;         ///< calibration hops
        std::uint32_t rescue_cooldown;     ///< calibration hops
        R             shadow_transition;   ///< as the spec
        R             shadow_ratio;        ///< as the spec
        std::uint32_t shadow_hold;         ///< calibration hops
        std::uint32_t hop;                 ///< the stage's hop, frames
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
        std::uint32_t hop;                     ///< the stage's hop, frames
    };

    // The compiled designer (src/canceller_design.cpp), in float and in double, each in its own
    // type throughout: the float one calls the maths library in single precision alone.

    /// The numbers `request` asks for at its hop, or the card's status.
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

    /// Whether numbers are a Kalman canceller's: the table's check, and the last of `from_spec()`'s.
    /// Each member in MuTap's domain, at any count of references.
    template <typename T>
    constexpr bool canceller_valid(const canceller_numbers<T>& n) noexcept {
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
        return core && rescue;
    }


    /// Whether numbers are an NLMS canceller's: the table's check, and the last of `from_spec()`'s.
    /// Each member in MuTap's domain, at any count of references.
    template <typename T>
    constexpr bool canceller_valid(const canceller_numbers<T, nlms>& n) noexcept {
        const bool finite = canceller_finite(n.step_size) && canceller_finite(n.regularization)
                            && canceller_finite(n.power_smoothing) && canceller_finite(n.relative_regularization)
                            && canceller_finite(n.ipc_smoothing) && canceller_finite(n.ipc_freeze_threshold)
                            && canceller_finite(n.transient_freeze_ratio);
        return finite && n.step_size > T(0) && n.step_size < T(2) && n.regularization > T(0)
               && n.power_smoothing >= T(0) && n.power_smoothing < T(1) && n.relative_regularization >= T(0)
               && n.ipc_smoothing >= T(0) && n.ipc_smoothing < T(1) && n.ipc_freeze_threshold >= T(0)
               && n.ipc_freeze_threshold <= T(1) && n.transient_freeze_ratio >= T(0);
    }


    /// What the compiled designer is asked of a prewhitening: its kind and storage, the stage's
    /// rate and hop, and its spec's members, those its kind does not read 0.
    template <typename R>
    struct prewhitening_request {
        prewhitening_kind kind;          ///< the policy's
        std::uint32_t     most_order;    ///< the policy's largest order
        std::uint32_t     most_lag;      ///< its longest lag, frames
        std::uint32_t     most_window;   ///< its longest window, frames
        std::uint32_t     hop;           ///< the stage's hop, frames
        R                 sample_rate;   ///< hertz
        std::uint32_t     order;         ///< as the spec
        R                 ridge;         ///< as the spec
        R                 window;        ///< seconds
        R                 lowest_pitch;  ///< hertz
        R                 highest_pitch; ///< hertz
        R                 largest_gain;  ///< as the spec
        R                 voicing;       ///< as the spec
        R                 warping;       ///< as the spec
    };

    /// The prewhitening numbers `request` asks for at its rate and hop, or the card's status.
    expected<prewhitening_numbers<float>, status>
    prewhitening_designed(const prewhitening_request<float>& request) noexcept;
    expected<prewhitening_numbers<double>, status>
    prewhitening_designed(const prewhitening_request<double>& request) noexcept;

    /// Whether a finite number is 0, either sign, by two orderings.
    template <typename T>
    constexpr bool prewhitening_zero(T x) noexcept {
        return !(x > T(0)) && !(x < T(0));
    }

    /// Whether numbers are a prewhitening's of `kind` within its storage at `hop`: the table's
    /// check, and the last of `from_spec()`'s. The order from 1 to the largest; the ridge above 0; the
    /// window whole hops, two at least and at most the longest; for the speech cascade the lags
    /// from 1, the shortest below the longest, the longest within the storage and half the window,
    /// the gain in (0, 1) and a finite voicing; for the warped predictor a warping in (-1, 1); and
    /// every field the kind does not read 0. Without prewhitening, every field 0.
    template <typename T>
    constexpr bool prewhitening_valid(const prewhitening_numbers<T>& n, prewhitening_kind kind, std::size_t most_order,
                                      std::size_t most_lag, std::size_t most_window, std::size_t hop) noexcept {
        const bool finite = canceller_finite(n.ridge) && canceller_finite(n.largest_gain) && canceller_finite(n.voicing)
                            && canceller_finite(n.warping);
        if (!finite) {
            return false;
        }
        const bool speech = kind == prewhitening_kind::speech;
        const bool warped = kind == prewhitening_kind::warped;
        const bool unread = (speech
                             || (n.shortest_lag == 0u && n.longest_lag == 0u && prewhitening_zero(n.largest_gain)
                                 && prewhitening_zero(n.voicing)))
                            && (warped || prewhitening_zero(n.warping));
        if (kind == prewhitening_kind::none) {
            return unread && n.order == 0u && prewhitening_zero(n.ridge) && n.window == 0u;
        }
        const bool plain = n.order >= 1u && n.order <= most_order && n.ridge > T(0) && n.window % hop == 0u
                           && n.window >= 2 * hop && n.window <= most_window;
        const bool pitch =
            !speech
            || (n.shortest_lag >= 1u && n.shortest_lag < n.longest_lag && n.longest_lag <= most_lag
                && 2u * std::size_t{n.longest_lag} <= n.window && n.largest_gain > T(0) && n.largest_gain < T(1));
        const bool warp = !warped || (n.warping > T(-1) && n.warping < T(1));
        return unread && plain && pitch && warp;
    }

} // namespace detail


/// A canceller's design over `Refs` references and `Mics` microphones in hops of `Hop`
/// frames: made only by `from_spec()` or `from_table()`. The Kalman core, the coupled Kalman core or
/// the NLMS core, with or without prewhitening; the Kalman core with or without a howl guard.
template <typename S, std::size_t Refs, std::size_t Mics, std::size_t Hop, typename Core = kalman,
          typename Prewhitening = no_prewhitening, typename Guard = no_guard>
class canceller_design : private detail::canceller_guard_part<Guard> {
    using prewhitening_traits           = detail::prewhitening_traits<Prewhitening>;
    using guard_part                    = detail::canceller_guard_part<Guard>;
    using spec_core                     = typename detail::canceller_spec_core<Core>::type;
    static constexpr bool k_prewhitened = prewhitening_traits::k_kind != detail::prewhitening_kind::none;
    static constexpr bool k_guarded     = detail::canceller_guard_traits<Guard>::k_guarded;
    static constexpr bool k_kalman      = detail::canceller_is_kalman<Core>::value;

    static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value || std::is_same<S, q31>::value,
                  "catenae: a canceller is float or double; at q31 its contract compiles and its arithmetic does not");
    static_assert(k_kalman || std::is_same<Core, nlms>::value,
                  "catenae: a canceller's core is the Kalman filter's or NLMS's");
    static_assert(!std::is_same<Core, coupled_kalman>::value || Refs <= 2,
                  "catenae: coupled_kalman takes two references at most");
    static_assert(!k_prewhitened || std::is_same<typename prewhitening_traits::sample, S>::value,
                  "catenae: a canceller's prewhitening is of its own format");
    static_assert(!k_prewhitened || prewhitening_traits::k_order >= 1,
                  "catenae: a canceller's predictor has a coefficient at least");
    static_assert(!k_prewhitened || prewhitening_traits::k_window >= 2 * Hop,
                  "catenae: a canceller's analysis window holds two hops at least");
    static_assert(prewhitening_traits::k_kind != detail::prewhitening_kind::speech
                      || prewhitening_traits::k_max_lag >= 2,
                  "catenae: a canceller's pitch search has two lags at least");
    static_assert(!k_guarded || std::is_same<Core, kalman>::value,
                  "catenae: a howl guard reads the Kalman core's uncertainty: a canceller with one is kalman");
    static_assert(!k_guarded || detail::canceller_guard_traits<Guard>::k_microphones == Mics,
                  "catenae: a canceller's howl guard guards each of its microphones");
    static_assert(Refs >= 1 && Mics >= 1, "catenae: a canceller has a reference and a microphone at least");

  public:
    using real         = detail::canceller_real_t<S>;                                   ///< its numbers' type
    using numbers_type = canceller_numbers<real, spec_core>;                            ///< the numbers
    using spec_type    = canceller_spec<S, Refs, Mics, spec_core, Prewhitening, Guard>; ///< what from_spec() takes

    /// The prewhitening's numbers, or nothing without it.
    using prewhitening_type          = std::conditional_t<k_prewhitened, prewhitening_numbers<real>, no_prewhitening>;
    static constexpr std::size_t hop = Hop; ///< its hop, frames

    /// The design `spec` asks for at `Hop` frames, or the card's status. Outside the audio
    /// path.
    static expected<canceller_design, status> from_spec(const spec_type& spec) noexcept {
        static_assert(!format_traits<S>::is_fixed_point,
                      "catenae: a fixed-point canceller is not designed: its arithmetic is refused at q31");
        const expected<numbers_type, status> numbers = detail::canceller_designed(request(spec));
        if (!numbers) {
            return unexpected(numbers.error());
        }
        if constexpr (k_prewhitened) {
            if (!composes(*numbers)) {
                return unexpected(status::unsupported);
            }
            const expected<prewhitening_numbers<real>, status> whitening =
                detail::prewhitening_designed(prewhitening_request(spec.prewhitening, spec.sample_rate));
            if (!whitening) {
                return unexpected(whitening.error());
            }
            return guarded(spec, *numbers, *whitening);
        }
        else {
            return guarded(spec, *numbers, prewhitening_type{});
        }
    }

    /// A design from its numbers, checked: a table that fails does not initialise a constant; at
    /// run time it reaches the handler. Without prewhitening.
    static constexpr canceller_design from_table(const numbers_type& numbers) noexcept {
        static_assert(!k_prewhitened, "catenae: a prewhitened canceller's table gives its prewhitening's numbers too");
        static_assert(!k_guarded, "catenae: a guarded canceller's table gives its guard too");
        detail::check_always(detail::canceller_valid(numbers), check::table_rejected);
        return canceller_design(numbers, prewhitening_type{}, guard_part{});
    }

    /// A guarded design from its numbers and its guard, checked the same way; a rescue with a
    /// guard fails too. Without prewhitening.
    template <typename G = Guard>
    static constexpr canceller_design from_table(const numbers_type& numbers, const G& howl) noexcept {
        static_assert(!k_prewhitened, "catenae: a prewhitened canceller's table gives its prewhitening's numbers too");
        static_assert(k_guarded && std::is_same<G, Guard>::value, "catenae: a table's guard is the canceller's");
        detail::check_always(detail::canceller_valid(numbers) && !(numbers.rescue_drop_ratio > real(0)),
                             check::table_rejected);
        return canceller_design(numbers, prewhitening_type{}, guard_part{howl});
    }

    /// A prewhitened design from its numbers and its prewhitening's, checked the same way; a
    /// rescue with prewhitening fails too.
    static constexpr canceller_design from_table(const numbers_type&      numbers,
                                                 const prewhitening_type& prewhitening) noexcept {
        static_assert(k_prewhitened, "catenae: a canceller without prewhitening has no prewhitening numbers");
        static_assert(!k_guarded, "catenae: a guarded canceller's table gives its guard too");
        detail::check_always(whitened_valid(numbers, prewhitening), check::table_rejected);
        return canceller_design(numbers, prewhitening, guard_part{});
    }

    /// A prewhitened, guarded design from its numbers, its prewhitening's and its guard, checked.
    template <typename G = Guard>
    static constexpr canceller_design from_table(const numbers_type& numbers, const prewhitening_type& prewhitening,
                                                 const G& howl) noexcept {
        static_assert(k_prewhitened, "catenae: a canceller without prewhitening has no prewhitening numbers");
        static_assert(k_guarded && std::is_same<G, Guard>::value, "catenae: a table's guard is the canceller's");
        detail::check_always(whitened_valid(numbers, prewhitening), check::table_rejected);
        return canceller_design(numbers, prewhitening, guard_part{howl});
    }

    /// The numbers its stage runs.
    constexpr const numbers_type& numbers() const noexcept {
        return m_numbers;
    }

    /// Its prewhitening's numbers.
    constexpr const prewhitening_type& prewhitening() const noexcept {
        return m_prewhitening;
    }

    /// Its howl guard.
    template <typename G = Guard, std::enable_if_t<!std::is_same<G, no_guard>::value, int> = 0>
    constexpr const G& guard() const noexcept {
        return guard_part::guard;
    }

    /// A copy with this howl guard: its thresholds from a soundcheck, say.
    template <typename G = Guard, std::enable_if_t<!std::is_same<G, no_guard>::value, int> = 0>
    constexpr canceller_design with_guard(const G& howl) const noexcept {
        canceller_design d  = *this;
        d.guard_part::guard = howl;
        return d;
    }

    /// A copy whose guard's detector reads a loop of `frames` frames, round trip; without a guard,
    /// the same design.
    constexpr canceller_design with_loop_period(std::uint32_t frames) const noexcept {
        canceller_design d = *this;
        if constexpr (k_guarded) {
            d.guard_part::guard = guard_part::guard.with_loop_period(frames);
        }
        else {
            static_cast<void>(frames);
        }
        return d;
    }

  private:
    constexpr canceller_design(const numbers_type& numbers, const prewhitening_type& prewhitening,
                               const guard_part& part) noexcept
    : guard_part(part)
    , m_numbers(numbers)
    , m_prewhitening(prewhitening) {}

    /// The design with its guard made from `spec`'s, or the guard's status; a guard with a
    /// rescue is refused.
    static expected<canceller_design, status> guarded(const spec_type& spec, const numbers_type& numbers,
                                                      const prewhitening_type& whitening) noexcept {
        if constexpr (k_guarded) {
            if (numbers.rescue_drop_ratio > real(0)) { // a lift returns A' to 0 dB, and the guard re-arms
                return unexpected(status::unsupported);
            }
            const expected<Guard, status> guard = Guard::from_spec(spec.guard, spec.sample_rate, Hop);
            if (!guard) {
                return unexpected(guard.error());
            }
            return canceller_design(numbers, whitening, guard_part{*guard});
        }
        else {
            static_cast<void>(spec);
            return canceller_design(numbers, whitening, guard_part{});
        }
    }

    /// Whether a prewhitened table's numbers and its prewhitening's can be run together.
    static constexpr bool whitened_valid(const numbers_type& numbers, const prewhitening_type& prewhitening) noexcept {
        return detail::canceller_valid(numbers) && composes(numbers)
               && detail::prewhitening_valid(prewhitening, prewhitening_traits::k_kind, prewhitening_traits::k_order,
                                             prewhitening_traits::k_max_lag, prewhitening_traits::k_window, Hop);
    }

    /// Whether the core's numbers compose with prewhitening: no rescue, which MuTap never ran on a
    /// prewhitened canceller.
    static constexpr bool composes(const numbers_type& numbers) noexcept {
        if constexpr (k_kalman) {
            return !(numbers.rescue_drop_ratio > real(0));
        }
        else {
            static_cast<void>(numbers);
            return true;
        }
    }

    /// What the designer is asked for a prewhitening `spec` at `rate`.
    template <typename Spec>
    static detail::prewhitening_request<real> prewhitening_request(const Spec& spec, real rate) noexcept {
        detail::prewhitening_request<real> q{prewhitening_traits::k_kind,
                                             static_cast<std::uint32_t>(prewhitening_traits::k_order),
                                             static_cast<std::uint32_t>(prewhitening_traits::k_max_lag),
                                             static_cast<std::uint32_t>(prewhitening_traits::k_window),
                                             static_cast<std::uint32_t>(Hop),
                                             rate,
                                             spec.order,
                                             spec.ridge,
                                             spec.window,
                                             real(0),
                                             real(0),
                                             real(0),
                                             real(0),
                                             real(0)};
        if constexpr (prewhitening_traits::k_kind == detail::prewhitening_kind::speech) {
            q.lowest_pitch  = spec.lowest_pitch;
            q.highest_pitch = spec.highest_pitch;
            q.largest_gain  = spec.largest_gain;
            q.voicing       = spec.voicing;
        }
        if constexpr (prewhitening_traits::k_kind == detail::prewhitening_kind::warped) {
            q.warping = spec.warping;
        }
        return q;
    }

    /// What the designer is asked for `spec` at this hop and these references.
    static auto request(const spec_type& spec) noexcept {
        if constexpr (k_kalman) {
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
                                                           static_cast<std::uint32_t>(Hop)};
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
                                                         static_cast<std::uint32_t>(Hop)};
        }
    }

    numbers_type      m_numbers;
    prewhitening_type m_prewhitening;
};


CATENAE_END_NAMESPACE

#endif // CATENAE_CANCELLER_DESIGN_H
