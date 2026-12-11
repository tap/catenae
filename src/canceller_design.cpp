/// @file canceller_design.cpp
/// @brief The canceller's designer (catenae/canceller_design.h), in float and in double.
//
// Copyright 2026 Timothy Place
//
// MuTap's `aec_chain_preset` rescales its factors and counts from the hop at which they were
// measured, 256 frames at 48 kHz, to the block it is given: r is the hop over that one, a factor f
// becomes f^r and a count n the larger of its least and floor(n / r) (MuTap's
// include/mutap/postfilter.h, at c6ce7a7, NOTICE.md). The designer does the same in the stage's
// type, so that a float design calls `powf` and nothing in double; in double its numbers are
// MuTap's preset's, field for field, at every geometry where the hop is not on the band's edge.
// MuTap has no preset for its NLMS core, whose smoothings are per block: the designer rescales them
// the same way, so that a time stays a time, and at the calibration hop moves nothing. Its domains
// are MuTap's `partitioned_fdaf::validated()`'s (include/mutap/fdaf.h). The prewhitening's window
// and pitch lags are MuTap's `pem_afc_preset`'s rules (include/mutap/afc_preset.h): the window's
// seconds rounded up to whole blocks, two at least, and each lag the rate over a pitch in hertz,
// rounded; MuTap's slack of 1e-9 blocks under the ceiling is 64 units in the last place of the
// quotient here, which a float design needs. Compiled at contraction off, as the core is.

#include "catenae/canceller_design.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

CATENAE_BEGIN_NAMESPACE


namespace detail {

    namespace {

        /// The least blocks each rescaled count is given (MuTap's preset).
        constexpr std::uint32_t k_least_narrowband_hold = 8;
        constexpr std::uint32_t k_least_rescue_hold     = 4;
        constexpr std::uint32_t k_least_rescue_cooldown = 16;
        constexpr std::uint32_t k_least_shadow_hold     = 6;

        /// n / r truncated, at least `least`; false where it passes 2^32 - 1.
        template <typename R>
        bool rescaled(std::uint32_t n, R ratio, std::uint32_t least, std::uint32_t& out) noexcept {
            const R blocks = static_cast<R>(n) / ratio;
            if (!(blocks < R(4294967296.0))) {
                return false;
            }
            const auto whole = static_cast<std::uint32_t>(blocks);
            out              = whole < least ? least : whole;
            return true;
        }

        template <typename R>
        expected<canceller_numbers<R>, status> designed(const canceller_request<R>& q) noexcept {
            const bool finite = canceller_finite(q.sample_rate) && canceller_finite(q.calibration_hop)
                                && canceller_finite(q.transition) && canceller_finite(q.noise_smoothing)
                                && canceller_finite(q.initial_uncertainty) && canceller_finite(q.uncertainty_decay)
                                && canceller_finite(q.regularization) && canceller_finite(q.transient_floor)
                                && canceller_finite(q.novelty_smoothing) && canceller_finite(q.novelty_floor)
                                && canceller_finite(q.prior_band_low) && canceller_finite(q.prior_band_high)
                                && canceller_finite(q.narrowband_guard) && canceller_finite(q.converge_ratio)
                                && canceller_finite(q.activity_ratio) && canceller_finite(q.rescue_drop_ratio)
                                && canceller_finite(q.shadow_transition) && canceller_finite(q.shadow_ratio);
            if (!finite) {
                return unexpected(status::invalid_argument);
            }
            if (!(q.sample_rate > R(0)) || !(q.calibration_hop > R(0))) {
                return unexpected(status::invalid_argument);
            }
            if (q.refs > 1u && (q.novelty_smoothing > R(0) || q.narrowband_guard > R(0))) {
                return unexpected(status::unsupported);
            }
            // MuTap's: (B / fs) / (256 / 48000), and the hop in the band or not.
            const R              hop     = static_cast<R>(q.block) / q.sample_rate;
            const R              ratio   = hop / q.calibration_hop;
            const bool           in_band = hop >= q.prior_band_low && hop <= q.prior_band_high;
            canceller_numbers<R> n{};
            n.transition          = q.transition;
            n.noise_smoothing     = std::pow(q.noise_smoothing, ratio);
            n.initial_uncertainty = q.initial_uncertainty;
            n.uncertainty_decay   = in_band ? q.uncertainty_decay : R(1);
            n.regularization      = q.regularization;
            n.transient_floor     = q.transient_floor;
            n.novelty_smoothing   = in_band ? q.novelty_smoothing : R(0);
            n.novelty_floor       = in_band ? q.novelty_floor : R(0);
            n.narrowband_guard    = q.narrowband_guard;
            n.adapt               = q.adapt;
            n.constrained         = q.constrained;
            n.converge_ratio      = q.converge_ratio;
            n.converge_hold       = q.converge_hold;
            n.activity_ratio      = q.activity_ratio;
            n.rescue_drop_ratio   = q.rescue_drop_ratio;
            n.shadow_transition   = q.shadow_transition;
            n.shadow_ratio        = q.shadow_ratio;
            n.narrowband_hold     = 0;
            if (q.narrowband_guard > R(0)
                && !rescaled(q.narrowband_hold, ratio, k_least_narrowband_hold, n.narrowband_hold)) {
                return unexpected(status::out_of_range);
            }
            if (!rescaled(q.rescue_hold, ratio, k_least_rescue_hold, n.rescue_hold)
                || !rescaled(q.rescue_cooldown, ratio, k_least_rescue_cooldown, n.rescue_cooldown)
                || !rescaled(q.shadow_hold, ratio, k_least_shadow_hold, n.shadow_hold)) {
                return unexpected(status::out_of_range);
            }
            if (!canceller_valid(n, q.refs)) {
                return unexpected(status::out_of_range);
            }
            return n;
        }

        template <typename R>
        expected<canceller_numbers<R, nlms>, status> designed(const canceller_request<R, nlms>& q) noexcept {
            const bool finite = canceller_finite(q.sample_rate) && canceller_finite(q.calibration_hop)
                                && canceller_finite(q.step_size) && canceller_finite(q.regularization)
                                && canceller_finite(q.power_smoothing) && canceller_finite(q.relative_regularization)
                                && canceller_finite(q.ipc_smoothing) && canceller_finite(q.ipc_freeze_threshold)
                                && canceller_finite(q.transient_freeze_ratio);
            if (!finite) {
                return unexpected(status::invalid_argument);
            }
            if (!(q.sample_rate > R(0)) || !(q.calibration_hop > R(0))) {
                return unexpected(status::invalid_argument);
            }
            // The domains before the powers, so that a factor outside [0, 1) is refused and not
            // raised.
            if (!(q.power_smoothing >= R(0)) || !(q.power_smoothing < R(1)) || !(q.ipc_smoothing >= R(0))
                || !(q.ipc_smoothing < R(1))) {
                return unexpected(status::out_of_range);
            }
            const R                    hop   = static_cast<R>(q.block) / q.sample_rate;
            const R                    ratio = hop / q.calibration_hop;
            canceller_numbers<R, nlms> n{};
            n.adapt                   = q.adapt;
            n.constrained             = q.constrained;
            n.step_size               = q.step_size;
            n.regularization          = q.regularization;
            n.power_smoothing         = std::pow(q.power_smoothing, ratio);
            n.relative_regularization = q.relative_regularization;
            n.ipc_smoothing           = std::pow(q.ipc_smoothing, ratio);
            n.ipc_step_scaling        = q.ipc_step_scaling;
            n.ipc_freeze_threshold    = q.ipc_freeze_threshold;
            n.transient_freeze_ratio  = q.transient_freeze_ratio;
            if (!canceller_valid(n, 1)) {
                return unexpected(status::out_of_range);
            }
            return n;
        }

        /// The analysis window's whole blocks: `seconds` at `rate` over the block, rounded up but for
        /// what the two products' rounding adds, two at least; 0 where it passes 2^32 - 1 frames.
        template <typename R>
        std::uint32_t window_frames(R seconds, R rate, std::uint32_t block) noexcept {
            const R blocks = seconds * rate / static_cast<R>(block);
            const R slack  = blocks * (R(64) * std::numeric_limits<R>::epsilon());
            const R whole  = std::ceil(blocks - slack);
            const R frames = (whole < R(2) ? R(2) : whole) * static_cast<R>(block);
            if (!(frames < R(4294967296.0))) {
                return 0;
            }
            return static_cast<std::uint32_t>(frames);
        }

        /// A lag of `rate` over `hertz` frames, rounded half away from zero; 0 where it passes 2^31.
        template <typename R>
        std::uint32_t lag_frames(R rate, R hertz) noexcept {
            const R frames = rate / hertz;
            if (!(frames < R(2147483648.0))) {
                return 0;
            }
            return static_cast<std::uint32_t>(std::lround(frames));
        }

        template <typename R>
        expected<prewhitening_numbers<R>, status> designed(const prewhitening_request<R>& q) noexcept {
            const bool finite = canceller_finite(q.sample_rate) && canceller_finite(q.ridge)
                                && canceller_finite(q.window) && canceller_finite(q.lowest_pitch)
                                && canceller_finite(q.highest_pitch) && canceller_finite(q.largest_gain)
                                && canceller_finite(q.voicing) && canceller_finite(q.warping);
            if (!finite) {
                return unexpected(status::invalid_argument);
            }
            if (!(q.sample_rate > R(0)) || !(q.window > R(0))) {
                return unexpected(status::invalid_argument);
            }
            prewhitening_numbers<R> n{};
            n.order  = q.order;
            n.ridge  = q.ridge;
            n.window = window_frames(q.window, q.sample_rate, q.block);
            if (q.kind == prewhitening_kind::speech) {
                if (!(q.lowest_pitch > R(0)) || !(q.highest_pitch > R(0))) {
                    return unexpected(status::invalid_argument);
                }
                n.shortest_lag = lag_frames(q.sample_rate, q.highest_pitch);
                n.longest_lag  = lag_frames(q.sample_rate, q.lowest_pitch);
                n.largest_gain = q.largest_gain;
                n.voicing      = q.voicing;
            }
            if (q.kind == prewhitening_kind::warped) {
                n.warping = q.warping;
            }
            if (!prewhitening_valid(n, q.kind, q.most_order, q.most_lag, q.most_window, q.block)) {
                return unexpected(status::out_of_range);
            }
            return n;
        }

    } // namespace

    expected<canceller_numbers<float>, status> canceller_designed(const canceller_request<float>& request) noexcept {
        return designed(request);
    }

    expected<canceller_numbers<double>, status> canceller_designed(const canceller_request<double>& request) noexcept {
        return designed(request);
    }

    expected<canceller_numbers<float, nlms>, status>
    canceller_designed(const canceller_request<float, nlms>& request) noexcept {
        return designed(request);
    }

    expected<canceller_numbers<double, nlms>, status>
    canceller_designed(const canceller_request<double, nlms>& request) noexcept {
        return designed(request);
    }

    expected<prewhitening_numbers<float>, status>
    prewhitening_designed(const prewhitening_request<float>& request) noexcept {
        return designed(request);
    }

    expected<prewhitening_numbers<double>, status>
    prewhitening_designed(const prewhitening_request<double>& request) noexcept {
        return designed(request);
    }

} // namespace detail


CATENAE_END_NAMESPACE
