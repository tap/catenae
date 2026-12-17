/// @file howl_guard.h
/// @brief `howl_guard`: a canceller's per-microphone gain over its convergence and a howl
/// detector on each residual, which arms, ducks, holds, re-arms, backs off and latches.
///
/// A feedback canceller protects its loop only once it has identified the room, and it says so
/// through two statistics: the uncertainty ratio A' (its variance's sum over its sum at reset) and
/// the shadow ratio D (its residual's smoothed power over a short shadow's). The guard reads both
/// each hop with a howl detector over each microphone's residual, and holds each microphone's
/// gain in one of six modes: arming from reset until the verdict (D and A' below their thresholds)
/// is held, open, open under the host's cap, ducked on a trip, releasing, and latched after its
/// strikes. A trip is the detector's level catch, or its growth while the verdict is not ok; a
/// verdict lost for a while after an ok ducks too. With several microphones a trip is attributed
/// to those within a margin of the loudest at the shared peak, all of them if one left out still
/// trips. Each gain moves by a ramp linear in decibels, through catenae's own log2 and exp2 with no
/// maths library, and the deepest duck among the microphones is the bus gain a loop applies after
/// its forward chain. MuTap's `howl_guard.h`, carried at c6ce7a7 (NOTICE.md), its comparisons in
/// the linear domain. A canceller holds it as its `Guard` (`canceller.h`), and forwards its three
/// events: `clear`, and a soundcheck's `begin_soundcheck` and `end_soundcheck`, whose medians,
/// 95th percentiles and maxima of D and A' suggest each microphone's thresholds.
///
/// | Contract   |                                                                                          |
/// |------------|------------------------------------------------------------------------------------------|
/// | Type       | `howl_guard<S, Mics, Detector>`, held in a canceller's design; S float or double         |
/// | Configured | `from_spec(spec, rate, hop)`: the policy in seconds and decibels, the shadow's time, the |
/// |            | detector's spec, MuTap's preset at a geometry `howl_guard_spec::feedback(rate, hop)`; or |
/// |            | `from_table(numbers, detector)`; each microphone's thresholds by `with_thresholds()`;    |
/// |            | the loop period by `with_loop_period()`                                                  |
/// | Detector   | `howl_detector<S, 1>` by default, or a configuration with a `state`, `reset`, `run`      |
/// |            | over a hop, `trigger`, `caught`, `verdict`, `power`, `peak_band`, `band_level` and       |
/// |            | `with_loop_period`; one whose type holds its hop takes only the guard's                  |
/// | State      | each microphone's mode, ramp, timers and counts, its detector's state, the hop's         |
/// |            | gains, the bus gain, and the soundcheck's histograms, 0.1 dB bins (8,000 bytes each)     |
/// | Events     | `clear`, `begin_soundcheck`, `end_soundcheck`: between calls, from the next hop          |
/// | Readings   | per microphone its mode, gain, level, strikes, trips, ducks, re-arms, hints, A', D,      |
/// |            | and the last soundcheck's statistics and suggested thresholds                            |
/// | Refuses    | a policy field not finite or outside MuTap's range, a rate, a hop or a shadow's time     |
/// |            | that is not above 0, a hop not its detector's where its type holds one                   |
/// | Limits     | its decisions as measured in a loop, moved from MuTap's by the linear comparisons        |
///
/// Its requirements, @reqref{CAT-HOWL-GUARD-001} to @reqref{CAT-HOWL-GUARD-017}, are in
/// `requirements/howl_guard.sdoc`, its limits @reqref{CAT-HOWL-GUARD-011} to
/// @reqref{CAT-HOWL-GUARD-016}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_HOWL_GUARD_H
#define CATENAE_HOWL_GUARD_H

#include <cmath>
#include <cstring>

#include "catenae/expected.h"
#include "catenae/howl_detector.h"
#include "catenae/log_domain.h"
#include "catenae/shift.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


/// A microphone's mode in the howl guard.
enum class howl_guard_mode : std::uint8_t {
    arming,      ///< from reset or a restart, at the arming gain, until the verdict is held
    open,        ///< at its restore level
    open_capped, ///< at the host's cap, with no declaration yet
    ducked,      ///< under its restore target by the duck
    releasing,   ///< ramping to its restore target
    latched,     ///< at its floor after its strikes
};


/// The howl guard's policy: MuTap's `guard_policy`, its times in seconds.
template <typename T>
struct howl_guard_policy {
    T             d_db;                      ///< the verdict needs D below this, decibels
    T             a_db;                      ///< and A' below this
    T             trip_hold;                 ///< seconds: not ok this long after an ok is lost
    T             release_hold;              ///< seconds: ok held this long declares, and releases
    T             quiet;                     ///< seconds: no detector verdict this long is quiet
    T             arming_duck_db;            ///< arming's gain is minus this
    T             arming_timeout;            ///< seconds: arming this long without a declaration is unprotected
    T             duck_db;                   ///< ducked sits this far under its restore target
    T             attack;                    ///< seconds: every fall of a gain ramps over this
    T             release_ramp;              ///< seconds: every rise
    T             rearm_timeout;             ///< seconds: ducked re-arms after this times 2^strikes, and quiet
    T             probation;                 ///< seconds: a trip this soon after opening is a strike
    T             strike_db;                 ///< each strike lowers the restore level by this
    std::uint32_t max_strikes;               ///< this many outside arming latch, 1 to 16
    T             strike_decay;              ///< seconds: open this long without a trip, a strike decays
    T             attribution_db;            ///< a microphone this close to the loudest at the peak takes a trip
    T             restart_a_db;              ///< A' at or above this after a fall: the canceller restarted
    T             soundcheck;                ///< seconds: the soundcheck's window
    T             soundcheck_d_margin_db;    ///< the suggested D threshold over its median
    T             soundcheck_a_margin_db;    ///< the suggested A' threshold over its median
    bool          capped;                    ///< whether the host set a ceiling
    T             cap_db;                    ///< the host's ceiling, at most 0, where capped
    bool          lost_in_probation_strikes; ///< a verdict lost in probation strikes as a trip does

    /// MuTap's defaults: the release experiment's thresholds, -1.235 and -23.842 dB, and the
    /// design note's times; no cap.
    static constexpr howl_guard_policy defaults() noexcept {
        return {T(-1.235), T(-23.842), T(0.3), T(1.5), T(1),  T(30), T(10), T(20), T(0.005), T(0.2), T(5), T(10),
                T(3),      3u,         T(60),  T(6),   T(-1), T(30), T(4),  T(3),  false,    T(0),   true};
    }

    /// A copy with this `d_db`.
    constexpr howl_guard_policy with_d_db(T value) const noexcept {
        return with(*this, &howl_guard_policy::d_db, value);
    }

    /// A copy with this `a_db`.
    constexpr howl_guard_policy with_a_db(T value) const noexcept {
        return with(*this, &howl_guard_policy::a_db, value);
    }

    /// A copy with this `trip_hold`.
    constexpr howl_guard_policy with_trip_hold(T value) const noexcept {
        return with(*this, &howl_guard_policy::trip_hold, value);
    }

    /// A copy with this `release_hold`.
    constexpr howl_guard_policy with_release_hold(T value) const noexcept {
        return with(*this, &howl_guard_policy::release_hold, value);
    }

    /// A copy with this `quiet`.
    constexpr howl_guard_policy with_quiet(T value) const noexcept {
        return with(*this, &howl_guard_policy::quiet, value);
    }

    /// A copy with this `arming_duck_db`.
    constexpr howl_guard_policy with_arming_duck_db(T value) const noexcept {
        return with(*this, &howl_guard_policy::arming_duck_db, value);
    }

    /// A copy with this `arming_timeout`.
    constexpr howl_guard_policy with_arming_timeout(T value) const noexcept {
        return with(*this, &howl_guard_policy::arming_timeout, value);
    }

    /// A copy with this `duck_db`.
    constexpr howl_guard_policy with_duck_db(T value) const noexcept {
        return with(*this, &howl_guard_policy::duck_db, value);
    }

    /// A copy with this `attack`.
    constexpr howl_guard_policy with_attack(T value) const noexcept {
        return with(*this, &howl_guard_policy::attack, value);
    }

    /// A copy with this `release_ramp`.
    constexpr howl_guard_policy with_release_ramp(T value) const noexcept {
        return with(*this, &howl_guard_policy::release_ramp, value);
    }

    /// A copy with this `rearm_timeout`.
    constexpr howl_guard_policy with_rearm_timeout(T value) const noexcept {
        return with(*this, &howl_guard_policy::rearm_timeout, value);
    }

    /// A copy with this `probation`.
    constexpr howl_guard_policy with_probation(T value) const noexcept {
        return with(*this, &howl_guard_policy::probation, value);
    }

    /// A copy with this `strike_db`.
    constexpr howl_guard_policy with_strike_db(T value) const noexcept {
        return with(*this, &howl_guard_policy::strike_db, value);
    }

    /// A copy with this `max_strikes`.
    constexpr howl_guard_policy with_max_strikes(std::uint32_t value) const noexcept {
        return with(*this, &howl_guard_policy::max_strikes, value);
    }

    /// A copy with this `strike_decay`.
    constexpr howl_guard_policy with_strike_decay(T value) const noexcept {
        return with(*this, &howl_guard_policy::strike_decay, value);
    }

    /// A copy with this `attribution_db`.
    constexpr howl_guard_policy with_attribution_db(T value) const noexcept {
        return with(*this, &howl_guard_policy::attribution_db, value);
    }

    /// A copy with this `restart_a_db`.
    constexpr howl_guard_policy with_restart_a_db(T value) const noexcept {
        return with(*this, &howl_guard_policy::restart_a_db, value);
    }

    /// A copy with this `soundcheck`.
    constexpr howl_guard_policy with_soundcheck(T value) const noexcept {
        return with(*this, &howl_guard_policy::soundcheck, value);
    }

    /// A copy with this `soundcheck_d_margin_db`.
    constexpr howl_guard_policy with_soundcheck_d_margin_db(T value) const noexcept {
        return with(*this, &howl_guard_policy::soundcheck_d_margin_db, value);
    }

    /// A copy with this `soundcheck_a_margin_db`.
    constexpr howl_guard_policy with_soundcheck_a_margin_db(T value) const noexcept {
        return with(*this, &howl_guard_policy::soundcheck_a_margin_db, value);
    }

    /// A copy with this `capped`.
    constexpr howl_guard_policy with_capped(bool value) const noexcept {
        return with(*this, &howl_guard_policy::capped, value);
    }

    /// A copy with this `cap_db`.
    constexpr howl_guard_policy with_cap_db(T value) const noexcept {
        return with(*this, &howl_guard_policy::cap_db, value);
    }

    /// A copy with this `lost_in_probation_strikes`.
    constexpr howl_guard_policy with_lost_in_probation_strikes(bool value) const noexcept {
        return with(*this, &howl_guard_policy::lost_in_probation_strikes, value);
    }
};


namespace detail {

    /// A detector's spec's preset at a geometry, `feedback(rate, hop)`.
    template <typename D, typename T>
    using detector_feedback_op = decltype(D::feedback(std::declval<T>(), std::declval<std::size_t>()));

    /// A detector's spec at `rate` and `hop`: its own `feedback(rate, hop)` where it has one, its
    /// defaults where it has not.
    template <typename D, typename T>
    constexpr D guard_detector_feedback(T rate, std::size_t hop) noexcept {
        if constexpr (k_is_detected<detector_feedback_op, D, T>) {
            return D::feedback(rate, hop);
        }
        else {
            static_cast<void>(rate);
            static_cast<void>(hop);
            return D::defaults();
        }
    }

} // namespace detail


/// What a howl guard is made from: its policy, the time constant of the shadow's powers, and its
/// detector's spec.
template <typename T, typename DetectorSpec>
struct howl_guard_spec {
    howl_guard_policy<T> policy;      ///< the state machine's thresholds and times
    T                    shadow_time; ///< seconds: the shadow ratio's powers' time constant, above 0
    DetectorSpec         detector;    ///< the detector's

    /// MuTap's: the policy's defaults, 51 ms (its AFC preset's 0.9742 at 64 frames and 48 kHz),
    /// and the detector's defaults.
    static constexpr howl_guard_spec defaults() noexcept {
        return {howl_guard_policy<T>::defaults(), T(0.051), DetectorSpec::defaults()};
    }

    /// MuTap's guard preset at `rate` and hops of `hop` frames: the defaults, the detector's spec at
    /// that geometry by its own `feedback(rate, hop)` where it has one (the library's detector's
    /// forces its top band and its fit), so the guard's `from_spec()` takes it at any rate and hop.
    /// The loop period is the loop's to write and the ceiling the caller's, as calibrations.
    static constexpr howl_guard_spec feedback(T rate, std::size_t hop) noexcept {
        return {howl_guard_policy<T>::defaults(), T(0.051), detail::guard_detector_feedback<DetectorSpec>(rate, hop)};
    }

    /// A copy with this `policy`.
    constexpr howl_guard_spec with_policy(const howl_guard_policy<T>& value) const noexcept {
        return with(*this, &howl_guard_spec::policy, value);
    }

    /// A copy with this `shadow_time`.
    constexpr howl_guard_spec with_shadow_time(T value) const noexcept {
        return with(*this, &howl_guard_spec::shadow_time, value);
    }

    /// A copy with this `detector`.
    constexpr howl_guard_spec with_detector(const DetectorSpec& value) const noexcept {
        return with(*this, &howl_guard_spec::detector, value);
    }
};


/// A howl guard's numbers, at its rate and hop: its thresholds as ratios, its gains in
/// decibels, its times in hops and its ramps in frames.
template <typename T>
struct howl_guard_numbers {
    T             d_threshold;               ///< the policy's D threshold, a power ratio
    T             a_threshold;               ///< the policy's A' threshold, a power ratio: a fall is below it
    T             restart;                   ///< A' at or above this after a fall is a restart
    T             arming_db;                 ///< arming's gain, at most 0
    T             duck_db;                   ///< 0 or above
    T             strike_db;                 ///< 0 or above
    T             cap_db;                    ///< at most 0, where capped
    T             attribution;               ///< a band's level over the loudest's that takes a trip, in (0, 1]
    T             shadow_smoothing;          ///< the shadow ratio's powers' factor per hop, in [0, 1)
    T             soundcheck_d_margin_db;    ///< over D's median
    T             soundcheck_a_margin_db;    ///< over A''s median
    std::uint32_t trip_ticks;                ///< hops, at least 1
    std::uint32_t release_ticks;             ///< hops, at least 1
    std::uint32_t quiet_ticks;               ///< hops
    std::uint32_t timeout_ticks;             ///< hops, at least 1
    std::uint32_t rearm_ticks;               ///< hops, at least 1
    std::uint32_t probation_ticks;           ///< hops
    std::uint32_t decay_ticks;               ///< hops, at least 1
    std::uint32_t window_ticks;              ///< the attribution's fallback window, hops, at least 1
    std::uint32_t soundcheck_ticks;          ///< hops, at least 1
    std::uint32_t attack_frames;             ///< a fall's ramp
    std::uint32_t release_frames;            ///< a rise's ramp
    std::uint32_t max_strikes;               ///< 1 to 16
    bool          capped;                    ///< whether the cap is set
    bool          lost_in_probation_strikes; ///< as the policy
};


/// One microphone's soundcheck: D's and A''s distributions over the window, from histograms of
/// 0.1 dB bins (D over [-60, 20) dB, A' over [-100, 20) dB, a value outside in the end bin), and
/// the thresholds they suggest.
template <typename T>
struct howl_guard_soundcheck {
    std::uint32_t hops;        ///< hops sampled; 0, nothing suggested
    T             d_median_db; ///< D's median, a bin's centre
    T             d_p95_db;    ///< its 95th percentile
    T             d_max_db;    ///< its highest occupied bin
    T             a_median_db; ///< A''s median
    T             a_p95_db;    ///< its 95th percentile
    T             a_max_db;    ///< its highest occupied bin
    T             d_db;        ///< suggested: D's median and the margin; not a number if none sampled
    T             a_db;        ///< suggested: A''s median and the margin; likewise
};


/// One microphone's reading of the guard.
template <typename T>
struct howl_guard_reading {
    howl_guard_mode          mode;        ///< its mode
    T                        gain_db;     ///< its gain at the end of the last hop
    T                        level_db;    ///< the restore level after strikes, 0 or below
    T                        uncertainty; ///< the last hop's A', a power ratio
    T                        shadow;      ///< the last hop's D, a power ratio
    std::uint32_t            strikes;     ///< strikes standing
    std::uint32_t            trips;       ///< trips applied since reset
    std::uint32_t            ducks;       ///< entries into ducked
    std::uint32_t            rearms;      ///< re-arms on the timer
    std::uint32_t            hints;       ///< growth while the verdict was ok, which ducks nothing
    std::uint32_t            watchdog;    ///< hops whose residual or statistics were not finite
    std::uint32_t            in_mode;     ///< hops in its mode
    bool                     ok;          ///< the last hop's verdict
    bool                     declared;    ///< whether the verdict has declared since reset or a restart
    bool                     latched;     ///< whether it is latched
    bool                     unprotected; ///< arming timed out, open under the cap, or latched
    bool                     tripped;     ///< whether the last hop tripped it, after attribution
    howl_guard_soundcheck<T> soundcheck;  ///< the last soundcheck's
};


namespace detail {

    /// The guard's counts saturate here.
    inline constexpr std::uint32_t k_guard_big = 0x40000000u;

    /// The soundcheck's histograms: 0.1 dB bins, D over [-60, 20) dB, A' over [-100, 20) dB.
    inline constexpr std::size_t k_guard_d_bins = 800;
    inline constexpr std::size_t k_guard_a_bins = 1200;
    inline constexpr std::size_t k_guard_bins   = k_guard_d_bins + k_guard_a_bins;
    inline constexpr int         k_guard_d_low  = -600; ///< tenths of a decibel
    inline constexpr int         k_guard_a_low  = -1000;

    /// 2^k, exactly, by squaring: k from -149 to 127 in float.
    template <typename T>
    constexpr T guard_power_of_two(int k) noexcept {
        T             result = T(1);
        T             base   = k < 0 ? T(0.5) : T(2);
        std::uint32_t n      = static_cast<std::uint32_t>(k < 0 ? -k : k);
        while (n != 0u) {
            if ((n & 1u) != 0u) {
                result *= base;
            }
            base *= base;
            n >>= 1u;
        }
        return result;
    }

    /// 10^(db / 20) without a maths library: db times log2(10) / 20 in Q7.24, its floor a power of
    /// two and its fraction `exp2_q4_27`'s, one rounding to T. Below -764 dB, or not a number, it
    /// is 2^-127's. The fraction is scaled to [1, 2] before the power of two, so no step is
    /// subnormal where the result is not, and a thread that flushes to zero gives the same bits.
    template <typename T>
    constexpr T guard_amplitude(T db) noexcept {
        constexpr T k_bits  = T(2786635.2592196884); // log2(10) / 20 in Q7.24 units
        constexpr T k_limit = T(127.0 * 16777216.0);
        T           x       = db * k_bits;
        x                   = x < k_limit ? x : k_limit;
        x                   = x > -k_limit ? x : -k_limit; // and not a number to the floor
        const auto e        = static_cast<std::int32_t>(x < T(0) ? x - T(0.5) : x + T(0.5));
        const auto whole    = shift_right(e, k_log_frac_bits);
        const auto frac     = e - shift_left(whole, k_log_frac_bits);
        const auto mant     = exp2_q4_27(frac); // [2^27, 2^28]
        return static_cast<T>(mant) * guard_power_of_two<T>(-k_gain_frac_bits) * guard_power_of_two<T>(whole);
    }

    /// 10^(db / 10), as `guard_amplitude` of 2 db.
    template <typename T>
    constexpr T guard_power(T db) noexcept {
        return guard_amplitude(db + db);
    }

    /// floor(100 log10(x)), tenths of a decibel of a power ratio, without a maths library: x's
    /// exponent, and its mantissa's top 32 bits through `log2_q7_24`; x positive and finite, a
    /// value below 2^-126 or above 2^127 at 2^-127's or 2^127's.
    template <typename T>
    inline std::int64_t guard_tenths(T x) noexcept {
        std::int64_t  exponent = 0;
        std::uint32_t top      = 0;
        if constexpr (std::is_same<T, double>::value) {
            std::uint64_t u = 0;
            std::memcpy(&u, &x, sizeof u);
            exponent = static_cast<std::int64_t>((u >> 52u) & 0x7FFu) - 1023;
            top      = static_cast<std::uint32_t>(((u & 0xFFFFFFFFFFFFFull) | 0x10000000000000ull) >> 21u);
        }
        else {
            std::uint32_t u = 0;
            std::memcpy(&u, &x, sizeof u);
            exponent = static_cast<std::int64_t>((u >> 23u) & 0xFFu) - 127;
            top      = ((u & 0x7FFFFFu) | 0x800000u) << 8u;
        }
        exponent = exponent < -127 ? -127 : (exponent > 127 ? 127 : exponent);
        const std::int64_t b =
            (log2_q7_24(top) - shift_left(std::int32_t{31}, k_log_frac_bits)) + shift_left(exponent, k_log_frac_bits);
        return shift_right(b * 2020178104, 50); // 100 log10(2) in Q6.26, then 24 + 26 bits
    }

    /// Whether two values are the same bits: a ramp at its target, a target unchanged.
    template <typename T>
    inline bool guard_same(T a, T b) noexcept {
        return std::memcmp(&a, &b, sizeof a) == 0;
    }

    /// Whether a value is finite, without the maths library.
    template <typename T>
    constexpr bool guard_finite(T x) noexcept {
        return x <= std::numeric_limits<T>::max() && x >= -std::numeric_limits<T>::max();
    }

    /// seconds of hops: MuTap's ceil(seconds / tick - 1e-6), at least 1, at most `k_guard_big`;
    /// the tolerance four of T's rounding units of the count where that is more than 1e-6, so that
    /// a float design counts what MuTap's double one does (0.3 s is 225 hops of 64 at 48 kHz).
    template <typename T>
    constexpr std::uint32_t guard_ticks(T seconds, T rate, std::size_t hop) noexcept {
        const T exact = seconds * rate / static_cast<T>(hop);
        const T slack = exact * T(4) * std::numeric_limits<T>::epsilon();
        const T t     = exact - (slack > T(1e-6) ? slack : T(1e-6));
        if (!(t > T(1))) {
            return 1u;
        }
        if (!(t < static_cast<T>(k_guard_big))) {
            return k_guard_big;
        }
        const auto whole = static_cast<std::uint32_t>(t);
        return static_cast<T>(whole) < t ? whole + 1u : whole;
    }

    /// seconds of frames, rounded half away from 0; 0 below 1.
    template <typename T>
    constexpr std::uint32_t guard_frames(T seconds, T rate) noexcept {
        const T n = seconds * rate + T(0.5);
        if (!(n >= T(1))) {
            return 0u;
        }
        return n < static_cast<T>(k_guard_big) ? static_cast<std::uint32_t>(n) : k_guard_big;
    }

    /// The guard's numbers from its policy, or why not. Outside the audio path; in the stage's
    /// type, its one call of the maths library the shadow's smoothing, `exp`.
    template <typename T>
    expected<howl_guard_numbers<T>, status> guard_designed(const howl_guard_policy<T>& p, T shadow_time, T rate,
                                                           std::size_t hop) noexcept {
        const T values[] = {p.d_db,
                            p.a_db,
                            p.trip_hold,
                            p.release_hold,
                            p.quiet,
                            p.arming_duck_db,
                            p.arming_timeout,
                            p.duck_db,
                            p.attack,
                            p.release_ramp,
                            p.rearm_timeout,
                            p.probation,
                            p.strike_db,
                            p.strike_decay,
                            p.attribution_db,
                            p.restart_a_db,
                            p.soundcheck,
                            p.soundcheck_d_margin_db,
                            p.soundcheck_a_margin_db,
                            p.cap_db,
                            shadow_time,
                            rate};
        for (const T v : values) {
            if (!guard_finite(v)) {
                return unexpected(status::invalid_argument);
            }
        }
        if (!(rate > T(0)) || hop == 0 || !(shadow_time > T(0))) {
            return unexpected(status::invalid_argument);
        }
        const auto  within = [](T v, T low, T high) { return v >= low && v <= high; };
        constexpr T k_long = T(1e6); // seconds
        const bool  times  = within(p.trip_hold, T(0), k_long) && within(p.release_hold, T(0), k_long)
                           && within(p.quiet, T(0), k_long) && within(p.arming_timeout, T(0), k_long)
                           && within(p.attack, T(0), T(100)) && within(p.release_ramp, T(0), T(100))
                           && within(p.rearm_timeout, T(0), k_long) && within(p.probation, T(0), k_long)
                           && within(p.strike_decay, T(0), k_long) && within(p.soundcheck, T(0), k_long);
        const bool levels =
            within(p.d_db, T(-120), T(120)) && within(p.a_db, T(-300), T(120)) && within(p.arming_duck_db, T(0), T(120))
            && within(p.duck_db, T(0), T(120)) && within(p.strike_db, T(0), T(60))
            && within(p.attribution_db, T(0), T(120)) && within(p.restart_a_db, T(-300), T(120))
            && within(p.soundcheck_d_margin_db, T(-120), T(120)) && within(p.soundcheck_a_margin_db, T(-120), T(120))
            && within(p.cap_db, T(-120), T(0)) && p.max_strikes >= 1u && p.max_strikes <= 16u;
        if (!times || !levels) {
            return unexpected(status::out_of_range);
        }
        howl_guard_numbers<T> n{};
        n.d_threshold               = guard_power(p.d_db);
        n.a_threshold               = guard_power(p.a_db);
        n.restart                   = guard_power(p.restart_a_db);
        n.arming_db                 = -p.arming_duck_db;
        n.duck_db                   = p.duck_db;
        n.strike_db                 = p.strike_db;
        n.cap_db                    = p.capped ? p.cap_db : T(0);
        n.attribution               = guard_amplitude(-p.attribution_db);
        n.shadow_smoothing          = std::exp(-static_cast<T>(hop) / (rate * shadow_time));
        n.soundcheck_d_margin_db    = p.soundcheck_d_margin_db;
        n.soundcheck_a_margin_db    = p.soundcheck_a_margin_db;
        n.trip_ticks                = guard_ticks(p.trip_hold, rate, hop);
        n.release_ticks             = guard_ticks(p.release_hold, rate, hop);
        n.quiet_ticks               = p.quiet > T(0) ? guard_ticks(p.quiet, rate, hop) : 0u;
        n.timeout_ticks             = guard_ticks(p.arming_timeout, rate, hop);
        n.rearm_ticks               = guard_ticks(p.rearm_timeout, rate, hop);
        n.probation_ticks           = p.probation > T(0) ? guard_ticks(p.probation, rate, hop) : 0u;
        n.decay_ticks               = guard_ticks(p.strike_decay, rate, hop);
        n.window_ticks              = guard_ticks(p.attack + T(0.05), rate, hop);
        n.soundcheck_ticks          = guard_ticks(p.soundcheck, rate, hop);
        n.attack_frames             = guard_frames(p.attack, rate);
        n.release_frames            = guard_frames(p.release_ramp, rate);
        n.max_strikes               = p.max_strikes;
        n.capped                    = p.capped;
        n.lost_in_probation_strikes = p.lost_in_probation_strikes;
        return n;
    }

    /// Whether a guard's numbers can be run: what `guard_designed` makes.
    template <typename T>
    constexpr bool guard_valid(const howl_guard_numbers<T>& n) noexcept {
        const T values[] = {n.d_threshold,
                            n.a_threshold,
                            n.restart,
                            n.arming_db,
                            n.duck_db,
                            n.strike_db,
                            n.cap_db,
                            n.attribution,
                            n.shadow_smoothing,
                            n.soundcheck_d_margin_db,
                            n.soundcheck_a_margin_db};
        for (const T v : values) {
            if (!guard_finite(v)) {
                return false;
            }
        }
        return n.d_threshold > T(0) && n.a_threshold > T(0) && n.restart > T(0) && n.arming_db <= T(0)
               && n.duck_db >= T(0) && n.strike_db >= T(0) && n.cap_db <= T(0) && n.attribution > T(0)
               && n.attribution <= T(1) && n.shadow_smoothing >= T(0) && n.shadow_smoothing < T(1) && n.trip_ticks >= 1u
               && n.release_ticks >= 1u && n.timeout_ticks >= 1u && n.rearm_ticks >= 1u && n.decay_ticks >= 1u
               && n.window_ticks >= 1u && n.soundcheck_ticks >= 1u && n.max_strikes >= 1u && n.max_strikes <= 16u;
    }

    /// One microphone's state in the guard.
    template <typename T>
    struct guard_microphone {
        howl_guard_mode mode;        ///< its mode
        T               cur;         ///< the gain at the end of the last hop, dB
        T               target;      ///< the ramp's target, dB
        T               target_gain; ///< its amplitude
        T               step;        ///< dB a frame while ramping
        T               ratio;       ///< its amplitude
        T               a;           ///< the last hop's A'
        T               d;           ///< and D
        T               level;       ///< the restore level, dB
        T               floor;       ///< the latched gain, dB
        std::uint32_t   set_seen;    ///< the count of its thresholds' settings it last ran on
        std::uint32_t   left;        ///< frames of the ramp left
        std::uint32_t   in_mode;     ///< hops in its mode
        std::uint32_t   ok_run;      ///< hops ok
        std::uint32_t   notok_run;   ///< hops not ok
        std::uint32_t   since;       ///< hops since the detector's last verdict
        std::uint32_t   hold;        ///< ducked: hops since entry or the last trip
        std::uint32_t   probation;   ///< hops of probation left
        std::uint32_t   decay;       ///< open hops without a trip, toward a strike's decay
        std::uint32_t   strikes;     ///< strikes standing
        std::uint32_t   trips;       ///< counts since reset
        std::uint32_t   ducks;
        std::uint32_t   rearms;
        std::uint32_t   hints;
        std::uint32_t   watchdog;    ///< hops not finite, since reset
        bool            ok;          ///< the last hop's verdict
        bool            ok_seen;     ///< lost is armed: an ok since the last duck, or held after a re-arm
        bool            rearm_hold;  ///< a re-arm on the timer: ok_seen waits for ok held
        bool            fell;        ///< A' below the policy's threshold since arming
        bool            declared;    ///< the verdict has declared
        bool            latched;     ///< latched
        bool            latch_notok; ///< latched, and not ok seen since
        bool            timed_out;   ///< arming timed out
        bool            raw_trip;    ///< this hop's trip, before attribution
        bool            trip;        ///< after
    };

    /// Whether a detector declares its hop in its type, as the library's does.
    template <typename D>
    constexpr bool k_detector_has_hop = k_is_detected<hop_frames_op, D>;

    /// Whether a detector decides at a hop of `Hop` frames: its own where it declares one.
    template <typename D, std::size_t Hop, bool = k_detector_has_hop<D>>
    struct detector_hop_fits : std::true_type {};

    template <typename D, std::size_t Hop>
    struct detector_hop_fits<D, Hop, true> : std::integral_constant<bool, D::hop_frames == Hop> {};

    /// The guard's detector of `spec` at `rate` and `hop`: a detector whose hop is in its type is
    /// made at the rate alone, and refuses another hop as out of range.
    template <typename D, typename Spec, typename R>
    expected<D, status> guard_detector(const Spec& spec, R rate, std::size_t hop) noexcept {
        if constexpr (k_detector_has_hop<D>) {
            if (hop != D::hop_frames) {
                return unexpected(status::out_of_range);
            }
            return D::from_spec(spec, rate);
        }
        else {
            return D::from_spec(spec, rate, hop);
        }
    }

} // namespace detail


/// A canceller's howl guard over `Mics` microphones, reading `Detector` on each residual: a
/// configuration, held in the canceller's design.
template <typename S, std::size_t Mics, typename Detector = howl_detector<S, 1>>
class howl_guard {
    static_assert(Mics >= 1, "catenae: a howl guard has a microphone at least");

  public:
    using real          = std::conditional_t<std::is_same<S, double>::value, double, float>; ///< its arithmetic
    using detector_type = Detector;                                                          ///< what it reads
    using spec_type     = howl_guard_spec<real, typename Detector::spec_type>;               ///< what from_spec() takes
    using numbers_type  = howl_guard_numbers<real>;                                          ///< what it runs
    using reading_type  = howl_guard_reading<real>;                                          ///< a microphone's
    using thresholds    = std::array<real, Mics>;                                            ///< a power ratio each
    using counts        = std::array<std::uint32_t, Mics>;                                   ///< a count each
    static constexpr std::size_t microphones = Mics;                                         ///< its microphones

    /// What one instance remembers over hops of `Hop` frames.
    template <std::size_t Hop>
    struct state {
        static_assert(detail::detector_hop_fits<Detector, Hop>::value,
                      "catenae: a guard's detector decides at its canceller's hop: name howl_detector<S, 1, Bands, "
                      "Hop> at that hop");

        std::array<detail::guard_microphone<real>, Mics>       microphones;   ///< each microphone's
        std::array<typename Detector::state, Mics>             detectors;     ///< each detector's
        std::array<real, Mics * Hop>                           gain;          ///< this hop's gains, by microphone
        std::array<real, Hop>                                  bus;           ///< this hop's bus gain
        std::array<std::uint32_t, Mics * detail::k_guard_bins> histograms;    ///< D's bins, then A''s
        std::array<howl_guard_soundcheck<real>, Mics>          soundcheck;    ///< the last soundcheck's
        std::uint32_t                                          sampling;      ///< soundcheck hops left; 0, none
        std::uint32_t                                          episode_age;   ///< hops since a microphone was left out
        std::uint32_t                                          episode_quiet; ///< hops since a trip in it
        std::uint32_t                                          fallbacks;     ///< every microphone ducked, since reset
        bool                                                   episode;       ///< one was left out
        bool                                                   capped;        ///< the cap it last ran on
    };

    /// The guard of `spec` at `rate` and `hop`, or its status. Outside the audio path.
    static expected<howl_guard, status> from_spec(const spec_type& spec, real rate, std::size_t hop) noexcept {
        const expected<numbers_type, status> numbers = detail::guard_designed(spec.policy, spec.shadow_time, rate, hop);
        if (!numbers) {
            return unexpected(numbers.error());
        }
        const expected<Detector, status> detector = detail::guard_detector<Detector>(spec.detector, rate, hop);
        if (!detector) {
            return unexpected(detector.error());
        }
        return howl_guard(*numbers, *detector);
    }

    /// A guard from its numbers and its detector, checked: a table that fails does not initialise
    /// a constant; at run time it reaches the handler. Each microphone at the policy's thresholds.
    static constexpr howl_guard from_table(const numbers_type& numbers, const Detector& detector) noexcept {
        check_always(detail::guard_valid(numbers), check::table_rejected);
        return howl_guard(numbers, detector);
    }

    /// Its numbers.
    constexpr const numbers_type& numbers() const noexcept {
        return m_numbers;
    }

    /// Its detector.
    constexpr const Detector& detector() const noexcept {
        return m_detector;
    }

    /// Microphone `mic`'s D threshold, a power ratio.
    constexpr real d_threshold(std::size_t mic) const noexcept {
        return m_d[mic];
    }

    /// Its A' threshold.
    constexpr real a_threshold(std::size_t mic) const noexcept {
        return m_a[mic];
    }

    /// A copy whose microphone `mic` runs on its own thresholds, in decibels, clamped as MuTap's are:
    /// a stored soundcheck, or the one just read; one that is not finite is kept. Thresholds set
    /// re-arm the lost verdict from the next hop, which then needs an ok under them first.
    constexpr howl_guard with_thresholds(std::size_t mic, real d_db, real a_db) const noexcept {
        howl_guard g = *this;
        if (detail::guard_finite(d_db)) {
            g.m_d[mic] = detail::guard_power(clamp_db(d_db, real(-120), real(120)));
        }
        if (detail::guard_finite(a_db)) {
            g.m_a[mic] = detail::guard_power(clamp_db(a_db, real(-300), real(120)));
        }
        ++g.m_set[mic];
        return g;
    }

    /// A copy whose detector reads a loop of `frames` frames, round trip.
    constexpr howl_guard with_loop_period(std::uint32_t frames) const noexcept {
        howl_guard g = *this;
        g.m_detector = m_detector.with_loop_period(frames);
        return g;
    }

    /// Every microphone to arming, at its gain at once; its detector, its counts and the
    /// soundcheck's histograms cleared.
    template <std::size_t Hop>
    void reset(state<Hop>& st) const noexcept {
        const real g  = arming_db();
        const real gl = detail::guard_amplitude(g);
        for (std::size_t m = 0; m < Mics; ++m) {
            m_detector.reset(st.detectors[m]);
            detail::guard_microphone<real>& s = st.microphones[m];
            s                                 = detail::guard_microphone<real>{};
            s.mode                            = howl_guard_mode::arming;
            s.cur                             = g;
            s.target                          = g;
            s.target_gain                     = gl;
            s.ratio                           = real(1);
            s.set_seen                        = m_set[m];
            s.since                           = m_numbers.quiet_ticks; // quiet from the start
        }
        std::fill(st.gain.begin(), st.gain.end(), gl);
        std::fill(st.bus.begin(), st.bus.end(), real(1));
        std::fill(st.histograms.begin(), st.histograms.end(), 0u);
        std::fill(st.soundcheck.begin(), st.soundcheck.end(), howl_guard_soundcheck<real>{});
        st.sampling      = 0;
        st.episode_age   = 0;
        st.episode_quiet = 0;
        st.fallbacks     = 0;
        st.episode       = false;
        st.capped        = m_numbers.capped;
    }

    /// Microphone `mic`'s residual hop, `Hop` values `stride` apart, through its detector,
    /// with its canceller's A' and D. Each microphone's, then `update`.
    template <std::size_t Hop>
    void analyze(state<Hop>& st, std::size_t mic, const real* residual, std::size_t stride, real uncertainty,
                 real shadow) const noexcept {
        m_detector.run(st.detectors[mic], residual, Hop, stride);
        detail::guard_microphone<real>& s = st.microphones[mic];
        // MuTap's watchdog: a residual that is not finite shows in the detector's power, a
        // statistic in itself; either sends the microphone to arming, as a restart does, with its
        // detector reset and its verdict a finite not ok, and counts.
        if (!detail::guard_finite(m_detector.power(st.detectors[mic]) + uncertainty + shadow)) {
            s.watchdog = count(s.watchdog);
            m_detector.reset(st.detectors[mic]);
            enter_arming(s);
            s.a  = real(1);
            s.d  = real(1);
            s.ok = false;
            return;
        }
        constexpr real tiny = std::numeric_limits<real>::min();
        s.a                 = std::max(uncertainty, tiny);
        s.d                 = std::max(shadow, tiny);
    }

    /// One hop of every microphone's policy from its analysis: the triggers, the attribution,
    /// each microphone's step, and this hop's gains.
    template <std::size_t Hop>
    void update(state<Hop>& st) const noexcept {
        if (st.capped && !m_numbers.capped) { // the cap removed: an undeclared microphone re-arms
            for (auto& s : st.microphones) {
                if (!s.declared && s.mode != howl_guard_mode::arming) {
                    enter_arming(s);
                }
            }
        }
        st.capped = m_numbers.capped;
        if (st.sampling > 0) {
            sample(st);
        }
        bool any = false;
        for (std::size_t m = 0; m < Mics; ++m) {
            detail::guard_microphone<real>& s = st.microphones[m];
            const typename Detector::state& d = st.detectors[m];
            if (s.set_seen != m_set[m]) { // thresholds set: an ok under them first
                s.ok_seen  = false;
                s.set_seen = m_set[m];
            }
            s.ok                    = s.d < m_d[m] && s.a < m_a[m];
            const howl_trigger tr   = m_detector.trigger(d);
            const bool         grow = tr == howl_trigger::growth;
            const bool         now  = m_detector.caught(d);
            s.raw_trip              = now || (grow && !s.ok);
            s.trip                  = false;
            if (grow && s.ok && !now) {
                s.hints = count(s.hints);
            }
            s.since = m_detector.verdict(d) ? 0u : count(s.since);
            any     = any || s.raw_trip;
        }
        attribute(st, any);
        for (auto& s : st.microphones) {
            step(s);
        }
        render(st);
    }

    /// out = microphone `mic`'s gains of this hop times in, `Hop` values `stride` apart; in
    /// may be out.
    template <std::size_t Hop>
    static void apply(const state<Hop>& st, std::size_t mic, const real* in, real* out, std::size_t stride) noexcept {
        const real* g = st.gain.data() + mic * Hop;
        for (std::size_t i = 0; i < Hop; ++i) {
            out[i * stride] = g[i] * in[i * stride];
        }
    }

    /// Microphone `mic`'s gains of this hop, `Hop` of them.
    template <std::size_t Hop>
    static const real* gains(const state<Hop>& st, std::size_t mic) noexcept {
        return st.gain.data() + mic * Hop;
    }

    /// This hop's bus gain, `Hop` values: the deepest duck among the microphones ducked or
    /// releasing, each relative to its restore target; 1 elsewhere.
    template <std::size_t Hop>
    static const real* bus(const state<Hop>& st) noexcept {
        return st.bus.data();
    }

    /// The host clears the back-off: no strike, a level of 0 dB, the latch released (a latched
    /// microphone releases), and arming's timeout started again. An event: between calls.
    template <std::size_t Hop>
    void clear(state<Hop>& st) const noexcept {
        for (auto& s : st.microphones) {
            s.strikes   = 0;
            s.level     = real(0);
            s.decay     = 0;
            s.timed_out = false;
            if (s.latched) {
                s.latched = false;
                if (s.mode == howl_guard_mode::latched) {
                    enter(s, howl_guard_mode::releasing);
                }
            }
            if (s.mode == howl_guard_mode::arming) {
                s.in_mode = 0;
            }
        }
    }

    /// The soundcheck starts: every histogram cleared, and from the next hop each microphone's
    /// D and A' sampled once a hop for the policy's window or until it ends. An event.
    template <std::size_t Hop>
    void begin_soundcheck(state<Hop>& st) const noexcept {
        std::fill(st.histograms.begin(), st.histograms.end(), 0u);
        std::fill(st.soundcheck.begin(), st.soundcheck.end(), howl_guard_soundcheck<real>{});
        st.sampling = m_numbers.soundcheck_ticks;
    }

    /// The soundcheck ends: each microphone's medians, 95th percentiles and maxima, and the
    /// thresholds they suggest, into its reading; the host writes those it keeps back by
    /// `with_thresholds()` and `set_design()`. An event.
    template <std::size_t Hop>
    void end_soundcheck(state<Hop>& st) const noexcept {
        st.sampling = 0;
        for (std::size_t m = 0; m < Mics; ++m) {
            howl_guard_soundcheck<real>& c = st.soundcheck[m];
            const std::uint32_t* const   h = st.histograms.data() + m * detail::k_guard_bins;
            c.hops                         = 0;
            for (std::size_t i = 0; i < detail::k_guard_d_bins; ++i) {
                c.hops += h[i];
            }
            if (c.hops == 0) { // nothing suggested: written back, with_thresholds() keeps each
                c.d_db = std::numeric_limits<real>::quiet_NaN();
                c.a_db = std::numeric_limits<real>::quiet_NaN();
                continue;
            }
            const std::uint32_t* const a = h + detail::k_guard_d_bins;
            c.d_median_db                = quantile(h, detail::k_guard_d_bins, c.hops, 1, 2, detail::k_guard_d_low);
            c.d_p95_db                   = quantile(h, detail::k_guard_d_bins, c.hops, 19, 20, detail::k_guard_d_low);
            c.d_max_db                   = quantile(h, detail::k_guard_d_bins, c.hops, 1, 1, detail::k_guard_d_low);
            c.a_median_db                = quantile(a, detail::k_guard_a_bins, c.hops, 1, 2, detail::k_guard_a_low);
            c.a_p95_db                   = quantile(a, detail::k_guard_a_bins, c.hops, 19, 20, detail::k_guard_a_low);
            c.a_max_db                   = quantile(a, detail::k_guard_a_bins, c.hops, 1, 1, detail::k_guard_a_low);
            c.d_db = clamp_db(c.d_median_db + m_numbers.soundcheck_d_margin_db, real(-120), real(120));
            c.a_db = clamp_db(c.a_median_db + m_numbers.soundcheck_a_margin_db, real(-300), real(120));
        }
    }

    /// Microphone `mic`'s reading.
    template <std::size_t Hop>
    static reading_type reading(const state<Hop>& st, std::size_t mic) noexcept {
        const detail::guard_microphone<real>& s = st.microphones[mic];
        reading_type                          r{};
        r.mode        = s.mode;
        r.gain_db     = s.cur;
        r.level_db    = s.level;
        r.uncertainty = s.a;
        r.shadow      = s.d;
        r.strikes     = s.strikes;
        r.trips       = s.trips;
        r.ducks       = s.ducks;
        r.rearms      = s.rearms;
        r.hints       = s.hints;
        r.watchdog    = s.watchdog;
        r.in_mode     = s.in_mode;
        r.ok          = s.ok;
        r.declared    = s.declared;
        r.latched     = s.latched;
        r.unprotected = s.timed_out || s.latched || s.mode == howl_guard_mode::open_capped;
        r.tripped     = s.trip;
        r.soundcheck  = st.soundcheck[mic];
        return r;
    }

    /// The attribution's fallbacks since reset: every microphone given the trip.
    template <std::size_t Hop>
    static std::uint32_t fallbacks(const state<Hop>& st) noexcept {
        return st.fallbacks;
    }

    /// Whether the soundcheck is sampling.
    template <std::size_t Hop>
    static bool soundchecking(const state<Hop>& st) noexcept {
        return st.sampling > 0;
    }

  private:
    constexpr howl_guard(const numbers_type& numbers, const Detector& detector) noexcept
    : m_numbers(numbers)
    , m_d(filled(numbers.d_threshold))
    , m_a(filled(numbers.a_threshold))
    , m_set{}
    , m_detector(detector) {}

    static constexpr thresholds filled(real value) noexcept {
        thresholds t{};
        for (std::size_t m = 0; m < Mics; ++m) {
            t[m] = value;
        }
        return t;
    }

    static constexpr real clamp_db(real v, real low, real high) noexcept {
        return v < low ? low : (v > high ? high : v);
    }

    static constexpr std::uint32_t count(std::uint32_t n) noexcept {
        return n < detail::k_guard_big ? n + 1u : n;
    }

    /// The q-quantile, `num` over `den`, of a histogram of `bins` holding n counts: the centre of
    /// the first bin whose cumulative count reaches ceil(q n), in decibels.
    static real quantile(const std::uint32_t* h, std::size_t bins, std::uint32_t n, std::uint64_t num,
                         std::uint64_t den, int low) noexcept {
        const std::uint64_t want   = (std::uint64_t{n} * num + den - 1) / den;
        const std::uint64_t target = want < 1u ? 1u : want;
        std::uint64_t       sum    = 0;
        std::size_t         i      = 0;
        for (; i < bins; ++i) {
            sum += h[i];
            if (sum >= target) {
                break;
            }
        }
        i = i < bins ? i : bins - 1;
        return static_cast<real>(static_cast<std::int64_t>(2 * i + 1) + 2 * std::int64_t{low}) / real(20);
    }

    /// One hop of the soundcheck: each microphone's D and A' into its histograms, a hop that
    /// is not finite skipped.
    template <std::size_t Hop>
    void sample(state<Hop>& st) const noexcept {
        const auto bin = [](std::int64_t tenths, int low, std::size_t bins) {
            const std::int64_t i    = tenths - low;
            const std::int64_t last = static_cast<std::int64_t>(bins) - 1;
            return static_cast<std::size_t>(i < 0 ? std::int64_t{0} : (i > last ? last : i));
        };
        for (std::size_t m = 0; m < Mics; ++m) {
            const detail::guard_microphone<real>& s = st.microphones[m];
            if (!detail::guard_finite(s.d) || !detail::guard_finite(s.a)) {
                continue;
            }
            std::uint32_t* const h = st.histograms.data() + m * detail::k_guard_bins;
            std::uint32_t&       d = h[bin(detail::guard_tenths(s.d), detail::k_guard_d_low, detail::k_guard_d_bins)];
            std::uint32_t&       a = h[detail::k_guard_d_bins
                                 + bin(detail::guard_tenths(s.a), detail::k_guard_a_low, detail::k_guard_a_bins)];
            d                      = d < 0xFFFFFFFFu ? d + 1u : d;
            a                      = a < 0xFFFFFFFFu ? a + 1u : a;
        }
        --st.sampling;
    }

    constexpr real arming_db() const noexcept {
        return m_numbers.capped ? std::min(m_numbers.arming_db, m_numbers.cap_db) : m_numbers.arming_db;
    }

    /// The gain releasing ramps to, and open, open under the cap and latched hold.
    constexpr real restore_db(const detail::guard_microphone<real>& s) const noexcept {
        if (s.latched) {
            return s.floor;
        }
        if (s.declared) {
            return s.level;
        }
        return m_numbers.capped ? std::min(m_numbers.cap_db, s.level) : arming_db();
    }

    constexpr real target_db(const detail::guard_microphone<real>& s) const noexcept {
        if (s.mode == howl_guard_mode::arming) {
            return arming_db();
        }
        if (s.mode == howl_guard_mode::ducked) {
            return restore_db(s) - m_numbers.duck_db;
        }
        return restore_db(s); // open, open under the cap, releasing, latched
    }

    void enter(detail::guard_microphone<real>& s, howl_guard_mode next) const noexcept {
        s.mode    = next;
        s.in_mode = 0;
        switch (next) {
        case howl_guard_mode::ducked:
            s.hold    = 0;
            s.ok_run  = 0;
            s.ok_seen = false;
            s.ducks   = count(s.ducks);
            break;
        case howl_guard_mode::open:
        case howl_guard_mode::open_capped:
            s.probation = m_numbers.probation_ticks;
            s.decay     = 0;
            break;
        case howl_guard_mode::latched:
            s.latch_notok = false;
            break;
        case howl_guard_mode::arming:
        case howl_guard_mode::releasing:
            break;
        }
    }

    /// Arming after a restart: the declaration, the latch and the timeout forgotten, the strikes
    /// kept.
    void enter_arming(detail::guard_microphone<real>& s) const noexcept {
        enter(s, howl_guard_mode::arming);
        s.fell       = false;
        s.latched    = false;
        s.declared   = false;
        s.ok_seen    = false;
        s.rearm_hold = false;
        s.timed_out  = false;
        s.ok_run     = 0;
    }

    /// A strike: the level lowered, the re-arm's timeout doubled; outside arming, the last one
    /// latches.
    void strike(detail::guard_microphone<real>& s) const noexcept {
        s.strikes = std::min(s.strikes + 1u, std::uint32_t{30});
        s.level   = -m_numbers.strike_db * static_cast<real>(std::min(s.strikes, m_numbers.max_strikes));
        s.decay   = 0;
        if (s.mode != howl_guard_mode::arming && s.strikes >= m_numbers.max_strikes && !s.latched) {
            s.latched = true;
            s.floor   = m_numbers.capped ? m_numbers.cap_db : s.level;
        }
    }

    /// This hop's trips, attributed: to the microphones whose band at the shared peak is within
    /// the margin of the loudest, and to every one if one left out still trips a window later.
    template <std::size_t Hop>
    void attribute(state<Hop>& st, bool any) const noexcept {
        if (!any) {
            st.episode_quiet = count(st.episode_quiet);
            if (st.episode && st.episode_quiet >= std::max(m_numbers.quiet_ticks, std::uint32_t{1})) {
                st.episode = false;
            }
            return;
        }
        st.episode_quiet = 0;
        if (Mics == 1) {
            st.microphones[0].trip = true;
            return;
        }
        if (st.episode && st.episode_age >= m_numbers.window_ticks) {
            for (auto& s : st.microphones) {
                s.trip = true;
            }
            st.fallbacks = count(st.fallbacks);
            st.episode   = false;
            return;
        }
        // The shared peak: the tripping microphone's with the largest hop power.
        std::size_t first = Mics;
        for (std::size_t m = 0; m < Mics; ++m) {
            if (st.microphones[m].raw_trip
                && (first == Mics || m_detector.power(st.detectors[m]) > m_detector.power(st.detectors[first]))) {
                first = m;
            }
        }
        const std::size_t band    = m_detector.peak_band(st.detectors[first]);
        real              loudest = m_detector.band_level(st.detectors[0], band);
        for (std::size_t m = 1; m < Mics; ++m) {
            loudest = std::max(loudest, m_detector.band_level(st.detectors[m], band));
        }
        bool left_out = false;
        for (std::size_t m = 0; m < Mics; ++m) {
            const bool in          = m_detector.band_level(st.detectors[m], band) >= loudest * m_numbers.attribution;
            st.microphones[m].trip = in;
            left_out               = left_out || !in;
        }
        if (left_out && !st.episode) {
            st.episode     = true;
            st.episode_age = 0;
        }
    }

    /// One hop of one microphone's state machine.
    void step(detail::guard_microphone<real>& s) const noexcept {
        const numbers_type& n = m_numbers;
        s.ok_run              = s.ok ? count(s.ok_run) : 0u;
        s.notok_run           = s.ok ? 0u : count(s.notok_run);
        // Lost arms on an ok hop; after a re-arm on the timer, only once ok is held.
        if (s.ok && (!s.rearm_hold || s.ok_run >= n.release_ticks)) {
            s.ok_seen    = true;
            s.rearm_hold = false;
        }
        s.in_mode        = count(s.in_mode);
        const bool quiet = s.since >= n.quiet_ticks;
        const bool lost  = s.declared && s.ok_seen && s.notok_run >= n.trip_ticks;
        const bool held  = s.ok_run >= n.release_ticks && quiet;
        if (s.trip) {
            s.trips = count(s.trips);
        }
        if (s.a < n.a_threshold) {
            s.fell = true;
        }
        if (s.mode != howl_guard_mode::arming && s.fell && s.a >= n.restart) {
            enter_arming(s);
            return;
        }
        switch (s.mode) {
        case howl_guard_mode::arming:
            step_arming(s, held, quiet);
            break;
        case howl_guard_mode::open:
            step_open(s, lost);
            break;
        case howl_guard_mode::open_capped:
            step_open_capped(s, held);
            break;
        case howl_guard_mode::ducked:
            step_ducked(s, held, quiet);
            break;
        case howl_guard_mode::releasing:
            step_releasing(s, lost);
            break;
        case howl_guard_mode::latched:
            step_latched(s, held);
            break;
        }
    }


    /// Arming: a trip is a strike and starts the hold again; ok held and quiet declares; the
    /// timeout leaves it unprotected, open under the cap where there is one.
    void step_arming(detail::guard_microphone<real>& s, bool held, bool quiet) const noexcept {
        if (s.trip) {
            strike(s);
            s.ok_run = 0;
        }
        else if (held) {
            s.declared  = true;
            s.timed_out = false;
            enter(s, howl_guard_mode::open);
        }
        else if (s.in_mode >= m_numbers.timeout_ticks) {
            s.timed_out = true;
            if (m_numbers.capped && quiet) {
                enter(s, howl_guard_mode::open_capped);
            }
        }
    }


    /// Open: a trip or a lost verdict ducks, a strike in probation; otherwise probation runs down
    /// and the strikes decay.
    void step_open(detail::guard_microphone<real>& s, bool lost) const noexcept {
        const numbers_type& n = m_numbers;
        if (s.trip) {
            if (s.probation > 0) {
                strike(s);
            }
            enter(s, howl_guard_mode::ducked);
        }
        else if (lost) {
            if (n.lost_in_probation_strikes && s.probation > 0) {
                strike(s);
            }
            enter(s, howl_guard_mode::ducked);
        }
        else {
            if (s.probation > 0) {
                --s.probation;
            }
            if (s.strikes > 0 && ++s.decay >= n.decay_ticks) {
                --s.strikes;
                s.level = -n.strike_db * static_cast<real>(std::min(s.strikes, n.max_strikes));
                s.decay = 0;
            }
        }
    }


    /// Open under the cap: a trip ducks, a strike in probation; ok held and quiet declares.
    void step_open_capped(detail::guard_microphone<real>& s, bool held) const noexcept {
        if (s.trip) {
            if (s.probation > 0) {
                strike(s);
            }
            enter(s, howl_guard_mode::ducked);
        }
        else if (held) {
            s.declared  = true;
            s.timed_out = false;
            enter(s, howl_guard_mode::releasing);
        }
        else if (s.probation > 0) {
            --s.probation;
        }
    }


    /// Ducked: a trip holds it; ok held and quiet releases; the re-arm timeout releases too, the
    /// lost verdict then waiting for ok held.
    void step_ducked(detail::guard_microphone<real>& s, bool held, bool quiet) const noexcept {
        if (s.trip) {
            s.hold   = 0;
            s.ok_run = 0;
            return;
        }
        s.hold = count(s.hold);
        if (held) {
            s.declared  = true;
            s.timed_out = false;
            enter(s, howl_guard_mode::releasing);
        }
        else if (quiet && s.hold >= rearm_ticks(s)) {
            s.ok_seen    = false;
            s.rearm_hold = true;
            s.notok_run  = 0;
            s.rearms     = count(s.rearms);
            enter(s, howl_guard_mode::releasing);
        }
    }


    /// Releasing: a trip is a strike and ducks, a lost verdict ducks; at the restore level it
    /// opens, or latches.
    void step_releasing(detail::guard_microphone<real>& s, bool lost) const noexcept {
        if (s.trip) {
            strike(s);
            enter(s, howl_guard_mode::ducked);
        }
        else if (lost) {
            enter(s, howl_guard_mode::ducked);
        }
        else if (s.left == 0 && detail::guard_same(s.cur, restore_db(s))) {
            if (s.latched) {
                enter(s, howl_guard_mode::latched);
            }
            else {
                enter(s, s.declared ? howl_guard_mode::open : howl_guard_mode::open_capped);
            }
        }
    }


    /// Latched: a trip ducks; a verdict that went not ok and then held ok releases the latch.
    void step_latched(detail::guard_microphone<real>& s, bool held) const noexcept {
        if (!s.ok) {
            s.latch_notok = true;
        }
        if (s.trip) {
            enter(s, howl_guard_mode::ducked);
        }
        else if (s.latch_notok && held) {
            s.latched  = false;
            s.declared = true;
            enter(s, howl_guard_mode::releasing);
        }
    }


    std::uint32_t rearm_ticks(const detail::guard_microphone<real>& s) const noexcept {
        const std::uint32_t shift = std::min(s.strikes, std::uint32_t{30});
        return m_numbers.rearm_ticks > (detail::k_guard_big >> shift) ? detail::k_guard_big
                                                                      : m_numbers.rearm_ticks << shift;
    }

    /// This hop's gains: each microphone's ramp toward its mode's target, linear in decibels and
    /// anchored again each hop, and the bus gain.
    template <std::size_t Hop>
    void render(state<Hop>& st) const noexcept {
        if (st.episode) {
            st.episode_age = count(st.episode_age);
        }
        std::fill(st.bus.begin(), st.bus.end(), real(1));
        for (std::size_t m = 0; m < Mics; ++m) {
            detail::guard_microphone<real>& s = st.microphones[m];
            aim(s);
            real* const g = st.gain.data() + m * Hop;
            ramp<Hop>(s, g);
            if (s.mode == howl_guard_mode::ducked || s.mode == howl_guard_mode::releasing) {
                const real inverse = real(1) / detail::guard_amplitude(restore_db(s));
                for (std::size_t k = 0; k < Hop; ++k) {
                    st.bus[k] = std::min(st.bus[k], std::min(g[k] * inverse, real(1)));
                }
            }
        }
    }


    /// A microphone's ramp aimed again where its mode's target moved: over the attack's frames
    /// down and the release's up, at once where that is 0.
    void aim(detail::guard_microphone<real>& s) const noexcept {
        const real tgt = target_db(s);
        if (detail::guard_same(tgt, s.target)) {
            return;
        }
        s.target              = tgt;
        s.target_gain         = detail::guard_amplitude(tgt);
        const std::uint32_t n = tgt < s.cur ? m_numbers.attack_frames : m_numbers.release_frames;
        if (n == 0) {
            s.cur  = tgt;
            s.left = 0;
        }
        else {
            s.step  = (tgt - s.cur) / static_cast<real>(n);
            s.ratio = detail::guard_amplitude(s.step);
            s.left  = n;
        }
    }


    /// A microphone's gains for the hop, g's `Hop` values, its ramp moved on.
    template <std::size_t Hop>
    static void ramp(detail::guard_microphone<real>& s, real* const g) noexcept {
        std::size_t i = 0;
        if (s.left > 0) {
            const std::size_t len = std::min<std::size_t>(Hop, s.left);
            // Frame i carries the ramp's (i + 1)th step; each hop starts again from cur, so a
            // rounding stays within a hop, and the last step lands on the target.
            real x = detail::guard_amplitude(s.cur + s.step);
            for (; i < len; ++i) {
                g[i] = x;
                x *= s.ratio;
            }
            s.left = static_cast<std::uint32_t>(s.left - len);
            if (s.left == 0) {
                s.cur      = s.target;
                g[len - 1] = s.target_gain;
            }
            else {
                s.cur += s.step * static_cast<real>(len);
            }
        }
        for (; i < Hop; ++i) {
            g[i] = s.target_gain;
        }
    }


    numbers_type m_numbers;  // the policy's
    thresholds   m_d;        // each microphone's D threshold
    thresholds   m_a;        // and A''s
    counts       m_set;      // each microphone's settings of them
    Detector     m_detector; // each microphone's detector's configuration
};


CATENAE_END_NAMESPACE

#endif // CATENAE_HOWL_GUARD_H
