/// @file residual_suppressor_design.cpp
/// @brief The residual suppressor's designer (catenae/residual_suppressor_design.h), in float and
/// in double.
//
// Copyright 2026 Timothy Place
//
// MuTap's `aec_chain_preset` rescales its suppressor's smoothings and counts from the hop at which
// they were measured, 256 frames at 48 kHz, to the hop it is given: r is the hop over that one, a
// factor f becomes f^r and a count n the larger of 8 and floor(n / r); its low band's bins are one
// past 300 Hz's at the analysis segment (MuTap's include/mutap/postfilter.h, at c6ce7a7,
// NOTICE.md). In float r is itself a float, so a quotient within 64 units in its last place below a
// whole number is taken as it, as the canceller's designer takes it. The levels are MuTap's
// `pow(10, -dB / 20)` in the stage's type, as its constructor and its chain's guard compute them.
// The designer does all of it in the stage's type, so that a float design calls `powf` and nothing
// in double. Its domains are MuTap's `residual_suppressor::validated()`'s, with the low band's
// edge, its cap and the guard's loss held at 0 or above. Compiled at contraction off, as the core
// is.

#include "catenae/residual_suppressor_design.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

CATENAE_BEGIN_NAMESPACE


namespace detail {

    namespace {

        /// The least hops each rescaled count is given (MuTap's preset).
        constexpr std::uint32_t k_least_count = 8;

        /// How far below a whole number a count's quotient is taken as that number, in units of the
        /// quotient: 64 in its last place in float, whose ratio of the hops can stand above the one
        /// double makes, and none in double, which truncates as MuTap's preset does.
        template <typename R>
        constexpr R k_suppressor_count_slack = R(0);

        template <>
        constexpr float k_suppressor_count_slack<float> = 64.0f * std::numeric_limits<float>::epsilon();

        /// n / r truncated, or the whole number above it where it lies within the format's slack
        /// below, at least `least`; false where it passes 2^32 - 1.
        template <typename R>
        bool suppressor_rescaled(std::uint32_t n, R ratio, std::uint32_t least, std::uint32_t& out) noexcept {
            const R hops  = static_cast<R>(n) / ratio;
            const R up    = std::ceil(hops);
            const R whole = up - hops <= hops * k_suppressor_count_slack<R> ? up : std::floor(hops);
            if (!(whole < R(4294967296.0))) {
                return false;
            }
            const auto count = static_cast<std::uint32_t>(whole);
            out              = count < least ? least : count;
            return true;
        }

        /// The hops the comfort fill takes to fall below 2^-20 of full scale once the segment holds
        /// only zeros: at most its bias times the segment's frames squared in each bin's power,
        /// which falls by the floor's smoothing a hop, raised by four of its units for the
        /// rounding of each step, and a hop more. One hop without the fill, whose output is then
        /// zero. False where the count passes 2^32 - 1.
        template <typename R>
        bool decay_hops(const residual_suppressor_numbers<R>& n, std::uint32_t segment, std::uint32_t& out) noexcept {
            if (!n.comfort_noise || !(n.floor_smoothing > R(0))) {
                out = 1;
                return true;
            }
            const R frames = static_cast<R>(segment);
            const R target = R(9.094947017729282379150390625e-13) / (n.floor_bias * frames * frames); // 2^-40
            if (!(target < R(1))) {
                out = 1;
                return true;
            }
            const R a = n.floor_smoothing + R(4) * std::numeric_limits<R>::epsilon();
            if (!(a < R(1))) {
                return false;
            }
            const R hops = std::ceil(std::log(target) / std::log(a)) + R(1);
            if (!(hops < R(4294967040.0))) {
                return false;
            }
            out = static_cast<std::uint32_t>(hops);
            return true;
        }

        template <typename R>
        expected<residual_suppressor_numbers<R>, status> designed(const suppressor_request<R>& q) noexcept {
            const bool finite = suppressor_finite(q.sample_rate) && suppressor_finite(q.calibration_hop)
                                && suppressor_finite(q.max_suppression_db) && suppressor_finite(q.over_subtraction)
                                && suppressor_finite(q.leakage_smoothing) && suppressor_finite(q.leakage_gate)
                                && suppressor_finite(q.gain_attack) && suppressor_finite(q.gain_release)
                                && suppressor_finite(q.release_snap) && suppressor_finite(q.low_band_hz)
                                && suppressor_finite(q.low_band_cap_db) && suppressor_finite(q.floor_smoothing)
                                && suppressor_finite(q.floor_bias) && suppressor_finite(q.guard_attenuation_db)
                                && suppressor_finite(q.activity_ratio) && suppressor_finite(q.converge_ratio);
            if (!finite) {
                return unexpected(status::invalid_argument);
            }
            if (!(q.sample_rate > R(0)) || !(q.calibration_hop > R(0))) {
                return unexpected(status::invalid_argument);
            }
            // MuTap's validated(), and the low band, its cap and the guard at 0 or above.
            const bool domain = q.max_suppression_db > R(0) && q.over_subtraction >= R(1)
                                && suppressor_unit(q.leakage_smoothing) && suppressor_unit(q.leakage_gate)
                                && suppressor_unit(q.gain_attack) && suppressor_unit(q.gain_release)
                                && suppressor_unit(q.floor_smoothing) && q.floor_window >= 1u && q.floor_bias > R(0)
                                && q.release_snap >= R(0) && q.low_band_hz >= R(0) && q.low_band_cap_db >= R(0)
                                && q.guard_attenuation_db >= R(0) && q.activity_ratio >= R(0)
                                && q.converge_ratio >= R(0) && q.converge_hold >= 1u;
            if (!domain) {
                return unexpected(status::out_of_range);
            }
            // MuTap's: (B / fs) / (256 / 48000).
            const R                        seconds = static_cast<R>(q.hop) / q.sample_rate;
            const R                        ratio   = seconds / q.calibration_hop;
            const std::uint32_t            bins    = q.segment / 2u + 1u;
            residual_suppressor_numbers<R> n{};
            n.suppression_floor = std::pow(R(10), -q.max_suppression_db / R(20));
            n.over_subtraction  = q.over_subtraction;
            n.leakage_smoothing = std::pow(q.leakage_smoothing, ratio);
            n.leakage_gate      = q.leakage_gate;
            n.gain_attack       = std::pow(q.gain_attack, ratio);
            n.gain_release      = std::pow(q.gain_release, ratio);
            n.release_snap      = q.release_snap;
            n.low_band_bins     = 0;
            if (q.low_band_hz > R(0)) {
                const R edge    = q.low_band_hz * static_cast<R>(q.segment) / q.sample_rate;
                n.low_band_bins = edge < static_cast<R>(bins - 1u) ? static_cast<std::uint32_t>(edge) + 1u : bins;
            }
            n.low_band_floor  = std::pow(R(10), -q.low_band_cap_db / R(20));
            n.floor_smoothing = std::pow(q.floor_smoothing, ratio);
            n.floor_bias      = q.floor_bias;
            n.comfort_noise   = q.comfort_noise;
            n.seed            = q.seed;
            n.guard_loss      = std::pow(R(10), -q.guard_attenuation_db / R(20));
            n.activity_ratio  = q.activity_ratio;
            n.converge_ratio  = q.converge_ratio;
            n.converge_hold   = q.converge_hold;
            if (!suppressor_rescaled(q.floor_window, ratio, k_least_count, n.floor_window)
                || !suppressor_rescaled(q.low_band_certify, ratio, k_least_count, n.low_band_certify)) {
                return unexpected(status::out_of_range);
            }
            std::uint32_t decay = 0;
            if (!decay_hops(n, q.segment, decay) || decay > 4294967295u - q.segment / q.hop) {
                return unexpected(status::out_of_range);
            }
            n.tail_hops = q.segment / q.hop + decay;
            if (!suppressor_valid(n, q.segment, q.hop)) {
                return unexpected(status::out_of_range);
            }
            return n;
        }

    } // namespace

    expected<residual_suppressor_numbers<float>, status>
    suppressor_designed(const suppressor_request<float>& request) noexcept {
        return designed(request);
    }

    expected<residual_suppressor_numbers<double>, status>
    suppressor_designed(const suppressor_request<double>& request) noexcept {
        return designed(request);
    }

} // namespace detail


CATENAE_END_NAMESPACE
