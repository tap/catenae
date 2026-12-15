/// @file residual_suppressor_design.h
/// @brief A residual suppressor's design: the numbers a `residual_suppressor` runs, made from a
/// spec in physical units by a designer in the stage's own type, or checked from a table.
///
/// A `residual_suppressor_spec` holds what a suppressor is asked for at a sample rate: its least
/// gain in dB, its over-subtraction, the smoothing of its spectra and the coherence past which a
/// bin's leakage is learned, its gains' attack, release and release snap, a low band below which
/// a bin the coherence has not certified is capped, the noise floor's smoothing, window and bias,
/// whether the comfort noise fills suppressed bins and its seed, and the receive guard, a loss on
/// the send while the references are active and the suppressor has not certified convergence. Its
/// smoothings and counts are given at a calibration hop, in seconds, and `from_spec()` rescales
/// them to the stage's hop as MuTap's preset does: a factor f to f^r and a count n to the larger of
/// 8 and floor(n / r), r the hop in seconds over the calibration hop, in `float` the whole number
/// above where n / r lies within 64 units in its last place below it; the guard's hold is not
/// rescaled. The low band's edge in hertz becomes the bins below it at the analysis segment, one
/// past the edge's. `defaults(rate)` is MuTap's suppressor's configuration, with no low band and
/// no guard; `echo(rate, hop)` is MuTap's `aec_chain_preset`'s, its floor's bias interpolated in
/// the hop as MuTap's is. The designer works in the stage's type, so a `float` design is made
/// without one operation in `double`, and the maths library's `pow` in that type can move a
/// gain's last bits between targets: pins are taken over designs given as tables. The designer
/// also counts the tail: the comfort fill's floor falls by the floor's smoothing each hop once the
/// analysis segment holds only zeros, from at most its bias times the segment's frames squared, and
/// the tail is the hops it takes to fall below 2^-20 of full scale. `from_table()` checks numbers
/// already made, a table that fails initialising no constant and at run time reaching
/// `check::table_rejected`.
///
/// | Contract  |                                                                                                    |
/// |-----------|----------------------------------------------------------------------------------------------------|
/// | A design  | `residual_suppressor_design<S, Hop, AnalysisBlocks>`, its segment `AnalysisBlocks Hop` frames      |
/// | Spec      | a rate and a calibration hop; levels in dB, the low band's edge in hertz; factors and counts at    |
/// |           | the calibration hop                                                                                |
/// | Rescaled  | the spectra's, the gains' and the floor's smoothings f to f^r, the floor's window and the low      |
/// |           | band's certification n to max(8, floor(n / r)), or in `float` to the whole number n / r lies       |
/// |           | within 64 ulps below; the guard's hold not                                                         |
/// | Tail      | hops of zeros to the comfort fill below 2^-20, counted from its bound; the segment's alone without |
/// | Refuses   | `invalid_argument`: a NaN, an infinity, a rate or a hop not above 0; `out_of_range`: a number      |
/// |           | outside MuTap's domain, a negative edge, cap or loss, or a count past 2^32 - 1                     |
/// | Table     | `from_table()`, checked as `from_spec()`'s result is; `check::table_rejected`                      |
/// | Formats   | float and double; at q31 the type compiles and `from_spec()` does not                              |
/// | Cost      | `from_spec()` on the caller's stack, outside the audio path: a `pow` per smoothing and level, a    |
/// |           | `log` for the tail, in its type                                                                    |
/// | Limits    | in `float`, within 10 ulps of MuTap's preset, made in `double` and rounded, and counts MuTap's     |
///
/// Its requirements, @reqref{CAT-RESIDUAL-SUPPRESSOR-DESIGN-001} to
/// @reqref{CAT-RESIDUAL-SUPPRESSOR-DESIGN-006}, are in `requirements/residual_suppressor_design.sdoc`,
/// its limit @reqref{CAT-RESIDUAL-SUPPRESSOR-DESIGN-006}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_RESIDUAL_SUPPRESSOR_DESIGN_H
#define CATENAE_RESIDUAL_SUPPRESSOR_DESIGN_H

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


namespace detail {

    /// What a suppressor's designer works in and its numbers are held in: double for a double
    /// stage, float for every other.
    template <typename S>
    using suppressor_real_t = std::conditional_t<std::is_same<S, double>::value, double, float>;

} // namespace detail


/// What a residual suppressor is designed from, in physical units: a rate in hertz, times in
/// seconds, levels in dB, and factors and counts at the calibration hop.
template <typename S>
struct residual_suppressor_spec {
    using real = detail::suppressor_real_t<S>; ///< the type the designer works in

    real          sample_rate;          ///< hertz, above 0
    real          calibration_hop;      ///< seconds: the hop the factors and counts below are given at
    real          max_suppression_db;   ///< the least gain a bin is given, in dB below unity, above 0
    real          over_subtraction;     ///< beta on the explained residual, 1 or above
    real          leakage_smoothing;    ///< the spectra's factor per calibration hop, in [0, 1)
    real          leakage_gate;         ///< the coherence past which a bin's leakage is learned, in [0, 1)
    real          gain_attack;          ///< a gain's factor toward more suppression, in [0, 1)
    real          gain_release;         ///< toward less, in [0, 1)
    real          release_snap;         ///< 0, or the factor past which a gain opens in one hop
    real          low_band_hz;          ///< hertz: the low band's edge, 0 for none
    real          low_band_cap_db;      ///< the most an uncertified low bin is suppressed, in dB, 0 or above
    std::uint32_t low_band_certify;     ///< calibration hops of certification that uncap a low bin
    real          floor_smoothing;      ///< the noise floor's power's factor per calibration hop, in [0, 1)
    std::uint32_t floor_window;         ///< calibration hops in each window of the minimum, 1 or more
    real          floor_bias;           ///< the minimum's factor, above 0, not rescaled
    bool          comfort_noise;        ///< whether suppressed bins are filled to the noise floor
    std::uint32_t seed;                 ///< the comfort noise's, each microphone's its own from it
    real          guard_attenuation_db; ///< the receive guard's loss in dB, 0 for none
    real          activity_ratio;       ///< a hop's reference power over its floor that is receive
    real          converge_ratio;       ///< the explained ratio the guard's latch waits above
    std::uint32_t converge_hold;        ///< hops it waits there, 1 or more, not rescaled

    /// MuTap's suppressor's configuration at `rate`: a floor of 40 dB, beta 1.2, smoothing 0.95
    /// and a gate of 0.9, attack 0.98 and release 0.85 with a snap of 4, the floor smoothed by
    /// 0.9 over windows of 128 hops at a bias of 4, the comfort noise on, all at 256 frames and
    /// 48 kHz; no low band and no guard.
    static constexpr residual_suppressor_spec defaults(real rate) noexcept {
        residual_suppressor_spec spec{};
        spec.sample_rate          = rate;
        spec.calibration_hop      = real(256) / real(48000);
        spec.max_suppression_db   = real(40);
        spec.over_subtraction     = real(1.2);
        spec.leakage_smoothing    = real(0.95);
        spec.leakage_gate         = real(0.9);
        spec.gain_attack          = real(0.98);
        spec.gain_release         = real(0.85);
        spec.release_snap         = real(4);
        spec.low_band_hz          = real(0);
        spec.low_band_cap_db      = real(1.5);
        spec.low_band_certify     = 56;
        spec.floor_smoothing      = real(0.9);
        spec.floor_window         = 128;
        spec.floor_bias           = real(4);
        spec.comfort_noise        = true;
        spec.seed                 = default_seed;
        spec.guard_attenuation_db = real(0);
        spec.activity_ratio       = real(16);
        spec.converge_ratio       = real(0.9);
        spec.converge_hold        = 20;
        return spec;
    }

    /// MuTap's echo preset at `rate` for a stage of `hop` frames (`aec_chain_preset`'s
    /// suppressor and its receive guard): the defaults with the low band below 300 Hz capped at
    /// 1.5 dB, the floor's bias 4 + 0.8 (r - 1) held between 3 and 5.6, r the hop over 256 frames
    /// at 48 kHz, and a guard of 14 dB while the references' hop power is 16 times its floor,
    /// latched once the explained ratio has stayed above 0.9 for 20 hops.
    static constexpr residual_suppressor_spec echo(real rate, std::size_t hop) noexcept {
        residual_suppressor_spec spec = defaults(rate);
        const real               r    = (static_cast<real>(hop) / rate) / spec.calibration_hop;
        const real               bias = real(4) + real(0.8) * (r - real(1));
        spec.low_band_hz              = real(300);
        spec.floor_bias               = bias < real(3) ? real(3) : (bias > real(5.6) ? real(5.6) : bias);
        spec.guard_attenuation_db     = real(14);
        return spec;
    }

    /// The seed the comfort noise has unless it is given one: MuTap's.
    static constexpr std::uint32_t default_seed = 0x2545F491u;

    /// A copy with this `sample_rate`.
    constexpr residual_suppressor_spec with_sample_rate(real value) const noexcept {
        return with(*this, &residual_suppressor_spec::sample_rate, value);
    }

    /// A copy with this `calibration_hop`.
    constexpr residual_suppressor_spec with_calibration_hop(real value) const noexcept {
        return with(*this, &residual_suppressor_spec::calibration_hop, value);
    }

    /// A copy with this `max_suppression_db`.
    constexpr residual_suppressor_spec with_max_suppression_db(real value) const noexcept {
        return with(*this, &residual_suppressor_spec::max_suppression_db, value);
    }

    /// A copy with this `over_subtraction`.
    constexpr residual_suppressor_spec with_over_subtraction(real value) const noexcept {
        return with(*this, &residual_suppressor_spec::over_subtraction, value);
    }

    /// A copy with this `leakage_smoothing`.
    constexpr residual_suppressor_spec with_leakage_smoothing(real value) const noexcept {
        return with(*this, &residual_suppressor_spec::leakage_smoothing, value);
    }

    /// A copy with this `leakage_gate`.
    constexpr residual_suppressor_spec with_leakage_gate(real value) const noexcept {
        return with(*this, &residual_suppressor_spec::leakage_gate, value);
    }

    /// A copy with this `gain_attack`.
    constexpr residual_suppressor_spec with_gain_attack(real value) const noexcept {
        return with(*this, &residual_suppressor_spec::gain_attack, value);
    }

    /// A copy with this `gain_release`.
    constexpr residual_suppressor_spec with_gain_release(real value) const noexcept {
        return with(*this, &residual_suppressor_spec::gain_release, value);
    }

    /// A copy with this `release_snap`.
    constexpr residual_suppressor_spec with_release_snap(real value) const noexcept {
        return with(*this, &residual_suppressor_spec::release_snap, value);
    }

    /// A copy with this `low_band_hz`.
    constexpr residual_suppressor_spec with_low_band_hz(real value) const noexcept {
        return with(*this, &residual_suppressor_spec::low_band_hz, value);
    }

    /// A copy with this `low_band_cap_db`.
    constexpr residual_suppressor_spec with_low_band_cap_db(real value) const noexcept {
        return with(*this, &residual_suppressor_spec::low_band_cap_db, value);
    }

    /// A copy with this `low_band_certify`.
    constexpr residual_suppressor_spec with_low_band_certify(std::uint32_t value) const noexcept {
        return with(*this, &residual_suppressor_spec::low_band_certify, value);
    }

    /// A copy with this `floor_smoothing`.
    constexpr residual_suppressor_spec with_floor_smoothing(real value) const noexcept {
        return with(*this, &residual_suppressor_spec::floor_smoothing, value);
    }

    /// A copy with this `floor_window`.
    constexpr residual_suppressor_spec with_floor_window(std::uint32_t value) const noexcept {
        return with(*this, &residual_suppressor_spec::floor_window, value);
    }

    /// A copy with this `floor_bias`.
    constexpr residual_suppressor_spec with_floor_bias(real value) const noexcept {
        return with(*this, &residual_suppressor_spec::floor_bias, value);
    }

    /// A copy with this `comfort_noise`.
    constexpr residual_suppressor_spec with_comfort_noise(bool value) const noexcept {
        return with(*this, &residual_suppressor_spec::comfort_noise, value);
    }

    /// A copy with this `seed`.
    constexpr residual_suppressor_spec with_seed(std::uint32_t value) const noexcept {
        return with(*this, &residual_suppressor_spec::seed, value);
    }

    /// A copy with this `guard_attenuation_db`.
    constexpr residual_suppressor_spec with_guard_attenuation_db(real value) const noexcept {
        return with(*this, &residual_suppressor_spec::guard_attenuation_db, value);
    }

    /// A copy with this `activity_ratio`.
    constexpr residual_suppressor_spec with_activity_ratio(real value) const noexcept {
        return with(*this, &residual_suppressor_spec::activity_ratio, value);
    }

    /// A copy with this `converge_ratio`.
    constexpr residual_suppressor_spec with_converge_ratio(real value) const noexcept {
        return with(*this, &residual_suppressor_spec::converge_ratio, value);
    }

    /// A copy with this `converge_hold`.
    constexpr residual_suppressor_spec with_converge_hold(std::uint32_t value) const noexcept {
        return with(*this, &residual_suppressor_spec::converge_hold, value);
    }
};


/// A residual suppressor's numbers, at its hop and its analysis segment.
template <typename T>
struct residual_suppressor_numbers {
    T             suppression_floor; ///< g_min: the least gain a bin is given, in (0, 1]
    T             over_subtraction;  ///< beta, 1 or above
    T             leakage_smoothing; ///< the spectra's factor per hop, in [0, 1)
    T             leakage_gate;      ///< in [0, 1)
    T             gain_attack;       ///< in [0, 1)
    T             gain_release;      ///< in [0, 1)
    T             release_snap;      ///< 0 or above; 0 off
    std::uint32_t low_band_bins;     ///< the bins below which an uncertified bin is capped; 0 off
    T             low_band_floor;    ///< g_low: the least gain there, in (0, 1]
    std::uint32_t low_band_certify;  ///< hops
    T             floor_smoothing;   ///< the noise floor's power's factor per hop, in [0, 1)
    std::uint32_t floor_window;      ///< hops, 1 or more
    T             floor_bias;        ///< above 0
    bool          comfort_noise;     ///< whether suppressed bins are filled
    std::uint32_t seed;              ///< the comfort noise's
    T             guard_loss;        ///< the receive guard's gain while receive is active, in (0, 1]; 1 none
    T             activity_ratio;    ///< 0 or above
    T             converge_ratio;    ///< 0 or above
    std::uint32_t converge_hold;     ///< hops, 1 or more
    std::uint32_t tail_hops;         ///< hops of zeros to the comfort fill below 2^-20, the segment's at least
};


namespace detail {

    /// What the compiled designer is asked: a spec's members and the stage's hop and segment,
    /// in the type it works in.
    template <typename R>
    struct suppressor_request {
        R             sample_rate;          ///< hertz
        R             calibration_hop;      ///< seconds
        R             max_suppression_db;   ///< as the spec
        R             over_subtraction;     ///< as the spec
        R             leakage_smoothing;    ///< at the calibration hop
        R             leakage_gate;         ///< as the spec
        R             gain_attack;          ///< at the calibration hop
        R             gain_release;         ///< at the calibration hop
        R             release_snap;         ///< as the spec
        R             low_band_hz;          ///< hertz
        R             low_band_cap_db;      ///< as the spec
        std::uint32_t low_band_certify;     ///< calibration hops
        R             floor_smoothing;      ///< at the calibration hop
        std::uint32_t floor_window;         ///< calibration hops
        R             floor_bias;           ///< as the spec
        bool          comfort_noise;        ///< as the spec
        std::uint32_t seed;                 ///< as the spec
        R             guard_attenuation_db; ///< as the spec
        R             activity_ratio;       ///< as the spec
        R             converge_ratio;       ///< as the spec
        std::uint32_t converge_hold;        ///< hops
        std::uint32_t hop;                  ///< the stage's hop, frames
        std::uint32_t segment;              ///< its analysis segment, frames
    };

    // The compiled designer (src/residual_suppressor_design.cpp), in float and in double, each in
    // its own type throughout: the float one calls the maths library in single precision alone.

    /// The numbers `request` asks for at its hop and segment, or the card's status.
    expected<residual_suppressor_numbers<float>, status>
    suppressor_designed(const suppressor_request<float>& request) noexcept;
    expected<residual_suppressor_numbers<double>, status>
    suppressor_designed(const suppressor_request<double>& request) noexcept;

    /// Whether a number is finite, without the maths library: a NaN compares false, and an
    /// infinity is past the largest value.
    template <typename T>
    constexpr bool suppressor_finite(T x) noexcept {
        return x <= std::numeric_limits<T>::max() && x >= -std::numeric_limits<T>::max();
    }

    /// Whether a factor is a smoothing's, in [0, 1).
    template <typename T>
    constexpr bool suppressor_unit(T x) noexcept {
        return x >= T(0) && x < T(1);
    }

    /// Whether numbers are a suppressor's at a segment of `segment` frames: the table's check,
    /// and the last of `from_spec()`'s. Each member in MuTap's domain.
    template <typename T>
    constexpr bool suppressor_valid(const residual_suppressor_numbers<T>& n, std::size_t segment,
                                    std::size_t hop) noexcept {
        const bool finite = suppressor_finite(n.suppression_floor) && suppressor_finite(n.over_subtraction)
                            && suppressor_finite(n.leakage_smoothing) && suppressor_finite(n.leakage_gate)
                            && suppressor_finite(n.gain_attack) && suppressor_finite(n.gain_release)
                            && suppressor_finite(n.release_snap) && suppressor_finite(n.low_band_floor)
                            && suppressor_finite(n.floor_smoothing) && suppressor_finite(n.floor_bias)
                            && suppressor_finite(n.guard_loss) && suppressor_finite(n.activity_ratio)
                            && suppressor_finite(n.converge_ratio);
        if (!finite) {
            return false;
        }
        const bool gains = n.suppression_floor > T(0) && n.suppression_floor <= T(1) && n.over_subtraction >= T(1)
                           && suppressor_unit(n.leakage_smoothing) && suppressor_unit(n.leakage_gate)
                           && suppressor_unit(n.gain_attack) && suppressor_unit(n.gain_release)
                           && n.release_snap >= T(0);
        const bool low   = n.low_band_bins <= segment / 2 + 1 && n.low_band_floor > T(0) && n.low_band_floor <= T(1);
        const bool floor = suppressor_unit(n.floor_smoothing) && n.floor_window >= 1u && n.floor_bias > T(0);
        const bool guard = n.guard_loss > T(0) && n.guard_loss <= T(1) && n.activity_ratio >= T(0)
                           && n.converge_ratio >= T(0) && n.converge_hold >= 1u;
        return gains && low && floor && guard && n.tail_hops >= segment / hop;
    }

} // namespace detail


/// A residual suppressor's design in hops of `Hop` frames over an analysis segment of
/// `AnalysisBlocks` hops: made only by `from_spec()` or `from_table()`.
template <typename S, std::size_t Hop, std::size_t AnalysisBlocks = 8>
class residual_suppressor_design {
    static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value || std::is_same<S, q31>::value,
                  "catenae: a residual suppressor is float or double; at q31 its contract compiles and its "
                  "arithmetic does not");
    static_assert(Hop >= 16 && Hop <= 2048 && (Hop & (Hop - 1)) == 0,
                  "catenae: a residual suppressor's hop is a power of two from 16 to 2048, as its canceller's");
    static_assert(AnalysisBlocks >= 4 && (AnalysisBlocks & (AnalysisBlocks - 1)) == 0,
                  "catenae: a residual suppressor's analysis segment is a power of two of hops, 4 at least");
    static_assert(AnalysisBlocks * Hop <= 8192,
                  "catenae: a residual suppressor's analysis segment is at most 8192 frames, its window's table");

  public:
    using real                           = detail::suppressor_real_t<S>;      ///< its numbers' type
    using numbers_type                   = residual_suppressor_numbers<real>; ///< the numbers
    using spec_type                      = residual_suppressor_spec<S>;       ///< what from_spec() takes
    static constexpr std::size_t hop     = Hop;                               ///< its hop, frames
    static constexpr std::size_t segment = AnalysisBlocks * Hop;              ///< its analysis segment, frames

    /// The design `spec` asks for at `Hop` frames, or the card's status. Outside the audio path.
    static expected<residual_suppressor_design, status> from_spec(const spec_type& spec) noexcept {
        static_assert(!format_traits<S>::is_fixed_point,
                      "catenae: a fixed-point residual suppressor is not designed: its arithmetic is refused at q31");
        const expected<numbers_type, status> numbers = detail::suppressor_designed(request(spec));
        if (!numbers) {
            return unexpected(numbers.error());
        }
        return residual_suppressor_design(*numbers);
    }

    /// A design from its numbers, checked: a table that fails does not initialise a constant; at
    /// run time it reaches the handler.
    static constexpr residual_suppressor_design from_table(const numbers_type& numbers) noexcept {
        detail::check_always(detail::suppressor_valid(numbers, segment, Hop), check::table_rejected);
        return residual_suppressor_design(numbers);
    }

    /// The numbers.
    constexpr const numbers_type& numbers() const noexcept {
        return m_numbers;
    }

  private:
    explicit constexpr residual_suppressor_design(const numbers_type& numbers) noexcept
    : m_numbers(numbers) {}

    /// What the designer is asked for `spec` at this hop and segment.
    static detail::suppressor_request<real> request(const spec_type& spec) noexcept {
        return {spec.sample_rate,
                spec.calibration_hop,
                spec.max_suppression_db,
                spec.over_subtraction,
                spec.leakage_smoothing,
                spec.leakage_gate,
                spec.gain_attack,
                spec.gain_release,
                spec.release_snap,
                spec.low_band_hz,
                spec.low_band_cap_db,
                spec.low_band_certify,
                spec.floor_smoothing,
                spec.floor_window,
                spec.floor_bias,
                spec.comfort_noise,
                spec.seed,
                spec.guard_attenuation_db,
                spec.activity_ratio,
                spec.converge_ratio,
                spec.converge_hold,
                static_cast<std::uint32_t>(Hop),
                static_cast<std::uint32_t>(segment)};
    }

    numbers_type m_numbers;
};


CATENAE_END_NAMESPACE

#endif // CATENAE_RESIDUAL_SUPPRESSOR_DESIGN_H
