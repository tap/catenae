/// @file dynamics_design.cpp
/// @brief The dynamics designers, an agc's among them: a spec in dB and frames to the numbers a
/// stage runs, in double (design-time arithmetic, compiled once).
//
// Copyright 2026 Timothy Place
//
// The gain computers' parameters are Giannoulis, Massberg and Reiss's ("Digital Dynamic Range
// Compressor Design: A Tutorial and Analysis", JAES 60(6), 2012): a threshold, a ratio and a
// knee of width W, in the log domain; the expander's are its downward mirror, with a range
// (Reiss and McPherson, "Audio Effects", 2014, ch. 6). A time constant tau gives the one-pole
// coefficient exp(-1 / tau), the paper's alpha with tau in frames.

#include "catenae/dynamics_design.h"

#include <cmath>
#include <cstdint>
#include <limits>

#include "catenae/agc_design.h"
#include "catenae/expected.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    namespace {

        /// dB to nepers: ln 10 / 20.
        constexpr double k_dynamics_db_to_neper = 0.11512925464970228420089957273422;

        /// The largest threshold, gain, knee or range a design is made for, in dB.
        constexpr double k_dynamics_max_db = 200.0;

        bool dynamics_finite_double(double x) noexcept {
            return x <= std::numeric_limits<double>::max() && x >= -std::numeric_limits<double>::max();
        }

        /// A level in dB that is finite and, within the card's bound, in range: the status
        /// if not.
        bool dynamics_level_ok(double db, status& why) noexcept {
            if (!dynamics_finite_double(db)) {
                why = status::invalid_argument;
                return false;
            }
            if (db > k_dynamics_max_db || db < -k_dynamics_max_db) {
                why = status::out_of_range;
                return false;
            }
            return true;
        }

        /// The lowest gate an agc is made for, less its reference, in dB: an envelope under 2^-64
        /// (-192.7 dB as a power) rests at 0, and the gate stays clear of that rest.
        constexpr double k_agc_least_gate_db = -190.0;

        /// A time constant that is finite and not negative.
        bool dynamics_time_ok(double frames) noexcept {
            return dynamics_finite_double(frames) && frames >= 0.0;
        }

        /// A ratio from 1 to infinity (false for a NaN).
        bool dynamics_ratio_ok(double r) noexcept {
            return r >= 1.0;
        }

        /// A knee's width: finite, not negative, within the bound; the status if not.
        bool dynamics_knee_ok(double db, status& why) noexcept {
            if (!dynamics_finite_double(db) || db < 0.0) {
                why = status::invalid_argument;
                return false;
            }
            if (db > k_dynamics_max_db) {
                why = status::out_of_range;
                return false;
            }
            return true;
        }

        /// A one-pole of time constant `frames`: exp(-1 / tau) and its complement
        /// -expm1(-1 / tau), each to double's precision; tau = 0 is instant.
        void dynamics_one_pole(double frames, double& alpha, double& complement) noexcept {
            if (frames > 0.0) {
                alpha      = std::exp(-1.0 / frames);
                complement = -std::expm1(-1.0 / frames);
            }
            else {
                alpha      = 0.0;
                complement = 1.0;
            }
        }

        // ---- Fixed point: the card's formats, from the double numbers ----

        /// ln 2: nepers to bits.
        constexpr double k_dynamics_ln2 = 0.69314718055994530941723212145817657;

        /// 2^24, 2^29, 2^30 and 2^31.
        constexpr double k_two_24 = 16777216.0;
        constexpr double k_two_29 = 536870912.0;
        constexpr double k_two_30 = 1073741824.0;
        constexpr double k_two_31 = 2147483648.0;

        /// v rounded half away from zero; v is inside an int32.
        std::int32_t rounded_int(double v) noexcept {
            return static_cast<std::int32_t>(std::llround(v));
        }

        /// A level in nepers as bits in Q8.24.
        std::int32_t bits_q8_24(double nepers) noexcept {
            return rounded_int(nepers / k_dynamics_ln2 * k_two_24);
        }

        /// A one-pole's coefficient in Q0.31, or false where it rounds to 1.
        bool pole_q0_31(double alpha, std::int32_t& q) noexcept {
            const long long v = std::llround(alpha * k_two_31);
            if (v >= 2147483648LL) {
                return false;
            }
            q = static_cast<std::int32_t>(v);
            return true;
        }

        /// A one-pole's step a in Q0.32, rounded half away from 0, held as its coefficient 2^32 - a,
        /// exp(-1 / tau), which a time of 0 makes 0; false where a rounds to 0.
        bool coefficient_q0_32(double step, std::uint32_t& coefficient) noexcept {
            const long long a = std::llround(std::ldexp(step, 32));
            if (a <= 0) {
                return false;
            }
            coefficient = static_cast<std::uint32_t>(4294967296LL - a);
            return true;
        }

        /// A knee of half width `half` bits (Q8.24): 2^29 / half as a mantissa in [2^30,
        /// 2^31) and a shift, so that t x mantissa >> shift is t / (2W) in Q0.31; zeros for a
        /// hard knee.
        void knee_q(std::int32_t half, std::int32_t& inverse, std::int32_t& shift) noexcept {
            if (half == 0) {
                inverse = 0;
                shift   = 0;
                return;
            }
            const double inv = k_two_29 / static_cast<double>(half);
            int          e   = 0;
            static_cast<void>(std::frexp(inv, &e)); // inv = m 2^e, m in [1/2, 1)
            int       s = 31 - e;
            long long m = std::llround(std::ldexp(inv, s));
            if (m >= 2147483648LL) { // rounded up to 2^31: one bit fewer
                m = 1073741824LL;
                --s;
            }
            inverse = static_cast<std::int32_t>(m);
            shift   = s;
        }

    } // namespace

    expected<compressor_numbers<double>, status> compressor_numbers_of(const compressor_spec& spec) noexcept {
        status why = status::invalid_argument;
        if (!dynamics_ratio_ok(spec.ratio) || !dynamics_time_ok(spec.attack_frames)
            || !dynamics_time_ok(spec.release_frames)) {
            return unexpected(status::invalid_argument);
        }
        if (!dynamics_level_ok(spec.threshold_db, why) || !dynamics_level_ok(spec.makeup_db, why)
            || !dynamics_knee_ok(spec.knee_db, why)) {
            return unexpected(why);
        }
        compressor_numbers<double> n{};
        const double               knee = spec.knee_db * k_dynamics_db_to_neper;
        n.threshold                     = spec.threshold_db * k_dynamics_db_to_neper;
        n.half_knee                     = 0.5 * knee;
        n.above                         = 1.0 - 1.0 / spec.ratio; // 1 at a ratio of infinity
        n.knee_scale                    = knee > 0.0 ? n.above / (2.0 * knee) : 0.0;
        n.makeup                        = spec.makeup_db * k_dynamics_db_to_neper;
        dynamics_one_pole(spec.attack_frames, n.attack, n.attack_complement);
        dynamics_one_pole(spec.release_frames, n.release, n.release_complement);
        return n;
    }

    expected<limiter_numbers<double>, status> limiter_numbers_of(const limiter_spec& spec) noexcept {
        status why = status::invalid_argument;
        if (!dynamics_time_ok(spec.release_frames)) {
            return unexpected(status::invalid_argument);
        }
        if (!dynamics_level_ok(spec.threshold_db, why)) {
            return unexpected(why);
        }
        limiter_numbers<double> n{};
        n.threshold = spec.threshold_db * k_dynamics_db_to_neper;
        n.ceiling   = std::exp(n.threshold);
        dynamics_one_pole(spec.release_frames, n.release, n.release_complement);
        return n;
    }

    expected<expander_numbers<double>, status> expander_numbers_of(const expander_spec& spec) noexcept {
        status why = status::invalid_argument;
        if (!dynamics_ratio_ok(spec.ratio) || !dynamics_time_ok(spec.attack_frames)
            || !dynamics_time_ok(spec.release_frames)) {
            return unexpected(status::invalid_argument);
        }
        if (!dynamics_level_ok(spec.threshold_db, why) || !dynamics_knee_ok(spec.knee_db, why)
            || !dynamics_level_ok(spec.range_db, why)) {
            return unexpected(why);
        }
        if (!(spec.range_db > 0.0)) {
            return unexpected(status::invalid_argument);
        }
        expander_numbers<double> n{};
        const double             knee = spec.knee_db * k_dynamics_db_to_neper;
        n.threshold                   = spec.threshold_db * k_dynamics_db_to_neper;
        n.half_knee                   = 0.5 * knee;
        n.below                       = spec.ratio - 1.0; // infinity for a gate
        n.knee_scale                  = knee > 0.0 ? n.below / (2.0 * knee) : 0.0;
        n.range                       = spec.range_db * k_dynamics_db_to_neper;
        dynamics_one_pole(spec.attack_frames, n.attack, n.attack_complement);
        dynamics_one_pole(spec.release_frames, n.release, n.release_complement);
        n.hold = spec.hold_frames;
        return n;
    }

    expected<compressor_numbers<std::int32_t>, status> fixed_numbers_of(const compressor_numbers<double>& n) noexcept {
        compressor_numbers<std::int32_t> q{};
        q.threshold = bits_q8_24(n.threshold);
        q.half_knee = bits_q8_24(n.half_knee);
        q.above     = rounded_int(n.above * k_two_30);
        knee_q(q.half_knee, q.knee_inverse, q.knee_shift);
        q.makeup = bits_q8_24(n.makeup);
        if (q.makeup >= k_dynamics_fixed_makeup || !pole_q0_31(n.attack, q.attack)
            || !pole_q0_31(n.release, q.release)) {
            return unexpected(status::out_of_range);
        }
        return q;
    }

    expected<limiter_numbers<std::int32_t>, status> fixed_numbers_of(const limiter_numbers<double>& n,
                                                                     int fraction_bits, std::int32_t largest) noexcept {
        limiter_numbers<std::int32_t> q{};
        q.threshold = bits_q8_24(n.threshold);
        // 2^T in the sample's units, rounded down, so that no sample within it is above 2^T.
        const double ceiling =
            std::floor(std::ldexp(std::exp2(static_cast<double>(q.threshold) / k_two_24), fraction_bits));
        if (ceiling < 1.0 || !pole_q0_31(n.release, q.release)) {
            return unexpected(status::out_of_range);
        }
        q.ceiling = ceiling >= static_cast<double>(largest) ? largest : static_cast<std::int32_t>(ceiling);
        return q;
    }

    expected<expander_numbers<std::int32_t>, status> fixed_numbers_of(const expander_numbers<double>& n) noexcept {
        expander_numbers<std::int32_t> q{};
        q.threshold = bits_q8_24(n.threshold);
        q.half_knee = bits_q8_24(n.half_knee);
        // R - 1 in Q16.16; from 32,768, and at a ratio of infinity, a gate.
        const double below = n.below * 65536.0;
        q.below            = below >= static_cast<double>(k_dynamics_gate) ? k_dynamics_gate : rounded_int(below);
        knee_q(q.half_knee, q.knee_inverse, q.knee_shift);
        q.range = bits_q8_24(n.range);
        q.hold  = n.hold;
        if (q.range <= 0 || !pole_q0_31(n.attack, q.attack) || !pole_q0_31(n.release, q.release)) {
            return unexpected(status::out_of_range);
        }
        return q;
    }

    expected<agc_scalars, status> agc_scalars_of(const agc_spec& spec) noexcept {
        const bool levels = dynamics_finite_double(spec.target_db) && dynamics_finite_double(spec.gate_db)
                            && dynamics_finite_double(spec.reference_db) && dynamics_finite_double(spec.max_gain_db)
                            && dynamics_finite_double(spec.min_gain_db);
        const bool sides = spec.max_gain_db >= 0.0 && spec.min_gain_db <= 0.0;
        const bool times = dynamics_time_ok(spec.integration_frames) && dynamics_time_ok(spec.gate_frames)
                           && dynamics_time_ok(spec.attack_frames) && dynamics_time_ok(spec.release_frames);
        if (!levels || !sides || !times) {
            return unexpected(status::invalid_argument);
        }
        // Two finite levels can differ by more than a double holds: such a difference is
        // infinite, and out of range as any other past the bound.
        const double target  = spec.target_db - spec.reference_db;
        const double gate    = spec.gate_db - spec.reference_db;
        const bool   inside  = target <= k_dynamics_max_db && target >= -k_dynamics_max_db;
        const bool   limits  = spec.max_gain_db <= k_dynamics_max_db && spec.min_gain_db >= -k_dynamics_max_db;
        const bool   gate_in = gate <= k_dynamics_max_db && gate >= k_agc_least_gate_db;
        if (!inside || !limits || !gate_in) {
            return unexpected(status::out_of_range);
        }
        agc_scalars n{};
        n.target     = target * k_dynamics_db_to_neper;
        n.gate       = std::pow(10.0, gate / 10.0);
        n.max_gain   = spec.max_gain_db * k_dynamics_db_to_neper;
        n.min_gain   = spec.min_gain_db * k_dynamics_db_to_neper;
        double alpha = 0.0; // the coefficient, which the agc does not keep
        dynamics_one_pole(spec.integration_frames, alpha, n.mean_step);
        dynamics_one_pole(spec.gate_frames, alpha, n.gate_step);
        dynamics_one_pole(spec.attack_frames, alpha, n.attack_step);
        dynamics_one_pole(spec.release_frames, alpha, n.release_step);
        return n;
    }

    expected<agc_fixed_scalars, status> agc_fixed_scalars_of(const agc_scalars& x, int power_bits) noexcept {
        agc_fixed_scalars q{};
        q.target   = bits_q8_24(x.target);
        q.max_gain = bits_q8_24(x.max_gain);
        q.min_gain = bits_q8_24(x.min_gain);
        // The gate in the power's units, rounded half away from 0; from 2^62 units it is held at
        // 2^62, which no power reaches, as a gate above every power is in float.
        const double units = std::ldexp(x.gate, power_bits);
        const double most  = std::ldexp(1.0, 62);
        q.gate             = units >= most ? k_agc_gate_most : static_cast<std::uint64_t>(std::round(units));
        const bool moves   = coefficient_q0_32(x.mean_step, q.mean_coefficient)
                           && coefficient_q0_32(x.gate_step, q.gate_coefficient)
                           && coefficient_q0_32(x.attack_step, q.attack_coefficient)
                           && coefficient_q0_32(x.release_step, q.release_coefficient);
        if (q.max_gain >= k_dynamics_fixed_makeup || q.gate == 0u || !moves) {
            return unexpected(status::out_of_range);
        }
        return q;
    }

    bool agc_weight_q2_14(double weight, std::uint16_t& word) noexcept {
        const long long w = std::llround(weight * 16384.0);
        if (w > 65535 || (weight > 0.0 && w == 0)) {
            return false;
        }
        word = static_cast<std::uint16_t>(w);
        return true;
    }

} // namespace detail


CATENAE_END_NAMESPACE
