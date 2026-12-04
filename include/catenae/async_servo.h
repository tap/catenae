/// @file async_servo.h
/// @brief The asynchronous converter's clock servo: a type-2 PI loop on the backlog, in three
/// stages, made from Hz and seconds into per-frame gains and run in float (PLAN.md 12).
///
/// | Contract   |                                                                              |
/// |------------|------------------------------------------------------------------------------|
/// | Plant      | the backlog, an integrator: d(backlog)/dt = rate (eps - eps_hat), eps the   |
/// |            | deviation f_in / f_out - 1 and eps_hat the estimate it applies               |
/// | Loop       | eps_hat = Kp e + Ki sum(e n), e the smoothed backlog less the target, in    |
/// |            | frames, n a pull's frames; Kp = 2 zeta w / rate, Ki = (w / rate)^2 a frame   |
/// | Stages     | acquire (10 Hz, its error through one pole at 50 Hz), track (1 Hz, 5 Hz),   |
/// |            | quiet (0.05 Hz, through three poles at 0.5 Hz, which always run)            |
/// | Promotion  | each when the quiet cascade's error stays within `lock_threshold_frames`   |
/// |            | for its hold (0.5 s, 2 s); the narrower stage's integrator then takes the   |
/// |            | estimate's mean over the hold                                               |
/// | Demotion   | track to acquire when its own error passes `unlock_threshold_frames` and   |
/// |            | half the largest push, quiet to track when the cascade's does              |
/// | Poles      | made in double: a pole of f Hz is exp(-2 pi f / rate) a frame, held in float |
/// |            | and raised to a pull's n by squaring; no libm, so `make` is constexpr       |
/// | Clamp      | the estimate and the integrator within 1.5 `max_deviation_ppm`             |
/// | State      | plain storage; the junction seeds it when it starts paying out              |
/// | Numbers    | float throughout `update`, compiled once (src/async_servo.cpp)              |
/// | Method     | SampleRateTap's pi_servo at 4496888 (its loop, three stages, smoothers,     |
/// |            | holds and hand-offs), NOTICE.md; the promotions judged on the quiet         |
/// |            | cascade, the hold's plain mean, the demotions' half push, float and         |
/// |            | per-frame poles are new                                                     |
/// | Rationale  | D21, D36, D37, PLAN.md 12, CF finding F1                                     |
///
/// Why the promotions are judged on the quiet cascade: the backlog a pull sees carries the
/// pattern of whole pushes against pulls, a sawtooth of up to a push repeating every
/// lcm(pull, push) frames (25-frame pulls beside 32-frame pushes: 420 Hz, about 10 frames).
/// Judged on the 50 Hz smoother alone, as the servo this one was ported from judged it, that ripple
/// never stays within a frame, and the loop never left acquisition (F1). The cascade removes it;
/// the loop keeps its single poles, whose phase margin a deeper prefilter would spend.
///
/// @req{CAT-ASYNC-SERVO-001} `make` rejects a rate or a number that is not finite and positive,
/// a damping that is not positive, an unlock threshold not above the lock threshold, and a
/// deviation outside (0, 100000] ppm with `status::invalid_argument`; a corner at or above half
/// the rate, and a hold that rounds to no frame at the rate or is above 4e9 frames, with
/// `status::out_of_range`; its gains are the card's, Kp, Ki and each pole within float's
/// rounding of the double formula.
///
/// @req{CAT-ASYNC-SERVO-002} At a constant backlog error the estimate moves by Kp and Ki as the
/// card states; it never leaves the clamp; a pull of n frames moves each smoother as n pulls of
/// one, within float's rounding.
///
/// @req{CAT-ASYNC-SERVO-003} The stages advance and fall back as the card states: acquire to
/// track after the hold with the cascade's error within the threshold, track to quiet after its
/// own, and back on an error past the unlock threshold.
///
/// @req{CAT-ASYNC-SERVO-004} At 16 kHz, its corners scaled by 16/48 and its holds by 48/16, the
/// converter keeps a sine at +200 ppm over 132, 117, 110 and 102 dB at 333, 2,000, 4,000 and
/// 6,500 Hz, in float and double.
///
/// @req{CAT-ASYNC-SERVO-005} Against its plant in 32-frame pulls at 48 kHz: at +300 ppm it locks
/// within 1.5 s, and after 30 s the backlog is within 0.05 of a frame and the estimate 1 ppm; a
/// drift of 1 ppm a second it follows within a frame, ending within 2 ppm; and from a lock at
/// +200 ppm through the promotion the backlog stays within the lock threshold.
///
/// @req{CAT-ASYNC-SERVO-006} Through the converter a clock drifting from 0 to +300 ppm in 30 s
/// is followed without leaving lock, an underrun or a resync, and it ends within 5 ppm.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_ASYNC_SERVO_H
#define CATENAE_ASYNC_SERVO_H

#include <cstdint>
#include <limits>

#include "catenae/detail/with.h"
#include "catenae/expected.h"
#include "catenae/namespace.h"

CATENAE_BEGIN_NAMESPACE


/// The servo's tuning in Hz and seconds: SampleRateTap's defaults, for any rate.
struct async_servo_spec {
    double acquire_bandwidth_hz    = 10.0;   ///< the acquire stage's loop bandwidth
    double track_bandwidth_hz      = 1.0;    ///< the track stage's
    double quiet_bandwidth_hz      = 0.05;   ///< the quiet stage's
    double damping                 = 1.0;    ///< zeta, 1 critically damped
    double acquire_smoother_hz     = 50.0;   ///< the acquire stage's error pole
    double track_smoother_hz       = 5.0;    ///< the track stage's error pole
    double quiet_smoother_hz       = 0.5;    ///< the quiet cascade's three poles
    double lock_threshold_frames   = 1.0;    ///< an error within this ...
    double lock_hold_seconds       = 0.5;    ///< ... this long: acquire to track
    double quiet_hold_seconds      = 2.0;    ///< ... and this long: track to quiet
    double unlock_threshold_frames = 24.0;   ///< an error past this, and half a push: back
    double max_deviation_ppm       = 1000.0; ///< the deviation it follows; clamped at 1.5 times

    /// A copy with this `acquire_bandwidth_hz`.
    constexpr async_servo_spec with_acquire_bandwidth_hz(double value) const noexcept {
        return detail::with(*this, &async_servo_spec::acquire_bandwidth_hz, value);
    }

    /// A copy with this `track_bandwidth_hz`.
    constexpr async_servo_spec with_track_bandwidth_hz(double value) const noexcept {
        return detail::with(*this, &async_servo_spec::track_bandwidth_hz, value);
    }

    /// A copy with this `quiet_bandwidth_hz`.
    constexpr async_servo_spec with_quiet_bandwidth_hz(double value) const noexcept {
        return detail::with(*this, &async_servo_spec::quiet_bandwidth_hz, value);
    }

    /// A copy with this `damping`.
    constexpr async_servo_spec with_damping(double value) const noexcept {
        return detail::with(*this, &async_servo_spec::damping, value);
    }

    /// A copy with this `acquire_smoother_hz`.
    constexpr async_servo_spec with_acquire_smoother_hz(double value) const noexcept {
        return detail::with(*this, &async_servo_spec::acquire_smoother_hz, value);
    }

    /// A copy with this `track_smoother_hz`.
    constexpr async_servo_spec with_track_smoother_hz(double value) const noexcept {
        return detail::with(*this, &async_servo_spec::track_smoother_hz, value);
    }

    /// A copy with this `quiet_smoother_hz`.
    constexpr async_servo_spec with_quiet_smoother_hz(double value) const noexcept {
        return detail::with(*this, &async_servo_spec::quiet_smoother_hz, value);
    }

    /// A copy with this `lock_threshold_frames`.
    constexpr async_servo_spec with_lock_threshold_frames(double value) const noexcept {
        return detail::with(*this, &async_servo_spec::lock_threshold_frames, value);
    }

    /// A copy with this `lock_hold_seconds`.
    constexpr async_servo_spec with_lock_hold_seconds(double value) const noexcept {
        return detail::with(*this, &async_servo_spec::lock_hold_seconds, value);
    }

    /// A copy with this `quiet_hold_seconds`.
    constexpr async_servo_spec with_quiet_hold_seconds(double value) const noexcept {
        return detail::with(*this, &async_servo_spec::quiet_hold_seconds, value);
    }

    /// A copy with this `unlock_threshold_frames`.
    constexpr async_servo_spec with_unlock_threshold_frames(double value) const noexcept {
        return detail::with(*this, &async_servo_spec::unlock_threshold_frames, value);
    }

    /// A copy with this `max_deviation_ppm`.
    constexpr async_servo_spec with_max_deviation_ppm(double value) const noexcept {
        return detail::with(*this, &async_servo_spec::max_deviation_ppm, value);
    }
};


/// The servo's stage, as a word of its state: zero, at rest, is acquire.
enum class async_stage : std::uint32_t {
    acquire, ///< wide, pulling in
    track,   ///< locked, following the push pattern's beat
    quiet,   ///< locked, narrow
};


/// What the servo remembers: plain storage, seeded when the junction starts paying out.
struct async_servo_state {
    float         fast;        ///< the acquire or track stage's smoothed backlog
    float         quiet[3];    ///< the quiet cascade
    float         integral;    ///< the loop's integrator: the estimate's slow part
    float         estimate;    ///< the latest estimate
    float         average;     ///< the hold's mean of the estimate
    float         average_sum; ///< the hold's sum of the estimate, a frame at a time
    std::uint32_t held;        ///< frames the error has stayed within the threshold
    async_stage   stage;       ///< acquire, track or quiet
};


namespace detail {

    /// exp(x) for x at most 0, in a constant expression: halved until small, summed as
    /// its series, then squared back.
    constexpr double async_exp(double x) noexcept {
        int halvings = 0;
        while (x < -0.25 && halvings < 64) {
            x *= 0.5;
            ++halvings;
        }
        double term = 1.0;
        double sum  = 1.0;
        for (int k = 1; k < 24; ++k) {
            term *= x / static_cast<double>(k);
            sum += term;
        }
        for (int i = 0; i < halvings; ++i) {
            sum *= sum;
        }
        return sum;
    }

    /// Whether a double is finite and above 0 (false for a NaN).
    constexpr bool async_positive(double x) noexcept {
        return x > 0.0 && x <= std::numeric_limits<double>::max();
    }

} // namespace detail


/// The servo's gains for one rate and one largest push: per-frame numbers in
/// float, made by `make`. A class, not an aggregate: only `make` produces one.
class async_servo {
  public:
    /// The gains of `spec` at `rate_hz` for pushes of up to `push` frames. Outside the
    /// audio path; a constant expression.
    static constexpr expected<async_servo, status> make(const async_servo_spec& spec, double rate_hz,
                                                        std::uint32_t push) noexcept {
        const double all[] = {rate_hz,
                              spec.acquire_bandwidth_hz,
                              spec.track_bandwidth_hz,
                              spec.quiet_bandwidth_hz,
                              spec.damping,
                              spec.acquire_smoother_hz,
                              spec.track_smoother_hz,
                              spec.quiet_smoother_hz,
                              spec.lock_threshold_frames,
                              spec.lock_hold_seconds,
                              spec.quiet_hold_seconds,
                              spec.unlock_threshold_frames,
                              spec.max_deviation_ppm};
        for (const double v : all) {
            if (!detail::async_positive(v)) {
                return unexpected(status::invalid_argument);
            }
        }
        if (spec.unlock_threshold_frames <= spec.lock_threshold_frames || spec.max_deviation_ppm > 100000.0) {
            return unexpected(status::invalid_argument);
        }
        const double half = 0.5 * rate_hz;
        if (spec.acquire_bandwidth_hz >= half || spec.track_bandwidth_hz >= half || spec.quiet_bandwidth_hz >= half
            || spec.acquire_smoother_hz >= half || spec.track_smoother_hz >= half || spec.quiet_smoother_hz >= half
            || spec.lock_hold_seconds * rate_hz > 4.0e9 || spec.quiet_hold_seconds * rate_hz > 4.0e9) {
            return unexpected(status::out_of_range);
        }
        if (frames_of(spec.lock_hold_seconds, rate_hz) == 0u || frames_of(spec.quiet_hold_seconds, rate_hz) == 0u) {
            return unexpected(status::out_of_range); // a hold of no frame has no mean
        }
        return async_servo(spec, rate_hz, push);
    }

    /// The deviation it follows, in ppm.
    constexpr float tolerance_ppm() const noexcept {
        return m_tolerance_ppm;
    }

    /// The proportional gain of a stage, per frame of error.
    constexpr float kp(async_stage s) const noexcept {
        return m_kp[index(s)];
    }

    /// The integral gain of a stage, per frame of error and frame of time.
    constexpr float ki(async_stage s) const noexcept {
        return m_ki[index(s)];
    }

    /// A stage's smoother pole, per frame: acquire's and track's error poles, quiet's cascade.
    constexpr float pole(async_stage s) const noexcept {
        return m_pole[index(s)];
    }

    /// The hold of a promotion out of `s` (acquire or track), in frames.
    constexpr std::uint32_t hold_frames(async_stage s) const noexcept {
        return m_hold[index(s) & 1u];
    }

    /// An error within this, in frames, counts toward a promotion.
    constexpr float lock_threshold() const noexcept {
        return m_lock;
    }

    /// An error past this, in frames, demotes: the spec's and half the largest push.
    constexpr float unlock_threshold() const noexcept {
        return m_unlock;
    }

    /// The clamp on the estimate and the integrator: 1.5 times the deviation.
    constexpr float limit() const noexcept {
        return m_limit;
    }

  private:
    constexpr async_servo(const async_servo_spec& spec, double rate, std::uint32_t push) noexcept
    : m_kp{gain_p(spec.acquire_bandwidth_hz, spec.damping, rate), gain_p(spec.track_bandwidth_hz, spec.damping, rate),
           gain_p(spec.quiet_bandwidth_hz, spec.damping, rate)}
    , m_ki{gain_i(spec.acquire_bandwidth_hz, rate), gain_i(spec.track_bandwidth_hz, rate),
           gain_i(spec.quiet_bandwidth_hz, rate)}
    , m_pole{pole_of(spec.acquire_smoother_hz, rate), pole_of(spec.track_smoother_hz, rate),
             pole_of(spec.quiet_smoother_hz, rate)}
    , m_hold{frames_of(spec.lock_hold_seconds, rate), frames_of(spec.quiet_hold_seconds, rate)}
    , m_lock(static_cast<float>(spec.lock_threshold_frames))
    , m_unlock(static_cast<float>(spec.unlock_threshold_frames + 0.5 * static_cast<double>(push)))
    , m_limit(static_cast<float>(1.5e-6 * spec.max_deviation_ppm))
    , m_tolerance_ppm(static_cast<float>(spec.max_deviation_ppm)) {}

    static constexpr double k_two_pi = 6.283185307179586476925286766559;

    static constexpr std::uint32_t index(async_stage s) noexcept {
        return static_cast<std::uint32_t>(s);
    }

    static constexpr float gain_p(double bandwidth, double damping, double rate) noexcept {
        return static_cast<float>(2.0 * damping * k_two_pi * bandwidth / rate);
    }

    static constexpr float gain_i(double bandwidth, double rate) noexcept {
        const double w = k_two_pi * bandwidth / rate;
        return static_cast<float>(w * w);
    }

    static constexpr float pole_of(double corner, double rate) noexcept {
        return static_cast<float>(detail::async_exp(-k_two_pi * corner / rate));
    }

    static constexpr std::uint32_t frames_of(double seconds, double rate) noexcept {
        return static_cast<std::uint32_t>(seconds * rate + 0.5);
    }

    float         m_kp[3];
    float         m_ki[3];
    float         m_pole[3];
    std::uint32_t m_hold[2];
    float         m_lock;
    float         m_unlock;
    float         m_limit;
    float         m_tolerance_ppm;
};


namespace detail {

    // The compiled servo (src/async_servo.cpp): float alone, on the consumer's thread.

    /// Every smoother at `value`: where the backlog jumps for a known reason.
    void async_servo_seed(async_servo_state& st, float value) noexcept;

    /// Back to acquire at `value`, the estimate kept or forgotten.
    void async_servo_restart(const async_servo& servo, async_servo_state& st, bool keep_estimate, float value) noexcept;

    /// One update, once a pull before it synthesises: `backlog` the frames buffered plus
    /// the read position's fraction, `frames` the pull's. Returns the estimate.
    float async_servo_update(const async_servo& servo, async_servo_state& st, float target, float backlog,
                             std::uint32_t frames) noexcept;

} // namespace detail


CATENAE_END_NAMESPACE

#endif // CATENAE_ASYNC_SERVO_H
