/// @file pink_noise_design.cpp
/// @brief The pink noise's designer: an RMS level and a crest factor to a gain and a clip level,
/// in double (PLAN.md 7.1: design-time arithmetic, compiled once).
// Copyright 2026 Timothy Place and the catenae contributors
//
// The sections' output is close to Gaussian (a sum of many draws; its kurtosis measures 2.89).
// A Gaussian of unit deviation clipped at +-c keeps the mean square
//     g(c) = 1 - 2 Q(c) - 2 c phi(c) + 2 c^2 Q(c),
// Q the upper tail and phi the density (the second moment of a clipped Gaussian; Van Vleck and
// Middleton, "The Spectrum of Clipped Noise", Proc. IEEE 54(1), 1966, treat the limiter this
// is). Its crest factor is then c / sqrt(g(c)), which rises with c, so the c for a crest factor
// is found by bisection; the gain brings the clipped RMS to the one asked for.
#include <cmath>
#include <limits>

#include "catenae/expected.h"
#include "catenae/pink_noise.h"

namespace catenae {
    inline namespace CATENAE_ABI {
        namespace detail {

            namespace {

                constexpr double k_pink_min_crest_db = 3.0;
                constexpr double k_pink_max_crest_db = 12.0;
                constexpr double k_pink_inv_sqrt_2   = 0.70710678118654752440084436210485;
                constexpr double k_pink_inv_sqrt_2pi = 0.39894228040143267793994605993438;
                constexpr double k_pink_ln10_over_20 = 0.11512925464970228420089957273422;

                bool pink_finite_double(double x) noexcept {
                    return x <= std::numeric_limits<double>::max() && x >= -std::numeric_limits<double>::max();
                }

                /// The mean square a unit Gaussian keeps when clipped at +-c.
                double pink_kept(double c) noexcept {
                    const double tail    = 0.5 * std::erfc(c * k_pink_inv_sqrt_2);
                    const double density = k_pink_inv_sqrt_2pi * std::exp(-0.5 * c * c);
                    return 1.0 - 2.0 * tail - 2.0 * c * density + 2.0 * c * c * tail;
                }

            } // namespace

            expected<pink_noise_numbers, status> pink_noise_design_numbers(const pink_noise_spec& spec,
                                                                           double                 sigma) noexcept {
                if (!pink_finite_double(spec.rms) || !(spec.rms > 0.0)) {
                    return unexpected<status>(status::invalid_argument);
                }
                if (!(spec.crest_db >= k_pink_min_crest_db && spec.crest_db <= k_pink_max_crest_db)) {
                    return unexpected<status>(status::out_of_range);
                }
                const double crest = std::exp(k_pink_ln10_over_20 * spec.crest_db);
                // c / sqrt(g(c)) is below any crest factor of 3 dB or more at 0.5 and above 12 dB at 8.
                double low  = 0.5;
                double high = 8.0;
                for (int i = 0; i < 64; ++i) {
                    const double mid = 0.5 * (low + high);
                    if (mid / std::sqrt(pink_kept(mid)) < crest) {
                        low = mid;
                    }
                    else {
                        high = mid;
                    }
                }
                const double c    = 0.5 * (low + high);
                const double kept = std::sqrt(pink_kept(c));
                return pink_noise_numbers{spec.rms / (sigma * kept), spec.rms * c / kept};
            }

        } // namespace detail
    } // namespace CATENAE_ABI
} // namespace catenae
