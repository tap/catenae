/// @file async_sine_fit.h
/// @brief The sine fit the asynchronous converter's quality is measured with, the standard library
/// alone, so the battery and the out-of-tree reference generator
/// (tools/reference/srt_async_quality.cpp) measure with one copy.
// Copyright 2026 Timothy Place and the catenae contributors
#ifndef CATENAE_TESTS_SUPPORT_ASYNC_SINE_FIT_H
#define CATENAE_TESTS_SUPPORT_ASYNC_SINE_FIT_H

#include <cmath>
#include <cstddef>
#include <vector>

namespace catenae_test {
    namespace async_fit {

        constexpr double pi = 3.14159265358979323846;

        /// A least-squares sine a sin(2 pi f n) + b cos(2 pi f n) + d.
        struct sine_fit {
            double amplitude;    ///< sqrt(a^2 + b^2)
            double phase;        ///< atan2(b, a)
            double residual_rms; ///< what the fit leaves
        };

        /// The fit of [sin, cos, 1] at `cycles` a sample to `y` from `first`, `count` samples.
        inline sine_fit fit_sine(const std::vector<double>& y, std::size_t first, std::size_t count, double cycles) {
            double ss = 0, sc = 0, s1 = 0, cc = 0, c1 = 0, n = 0, ys = 0, yc = 0, y1 = 0;
            for (std::size_t i = 0; i < count; ++i) {
                const double s = std::sin(2.0 * pi * cycles * static_cast<double>(i));
                const double c = std::cos(2.0 * pi * cycles * static_cast<double>(i));
                const double v = y[first + i];
                ss += s * s;
                sc += s * c;
                s1 += s;
                cc += c * c;
                c1 += c;
                n += 1.0;
                ys += v * s;
                yc += v * c;
                y1 += v;
            }
            // The normal equations, by Cramer's rule.
            const double det = ss * (cc * n - c1 * c1) - sc * (sc * n - c1 * s1) + s1 * (sc * c1 - cc * s1);
            const double a   = (ys * (cc * n - c1 * c1) - sc * (yc * n - c1 * y1) + s1 * (yc * c1 - cc * y1)) / det;
            const double b   = (ss * (yc * n - c1 * y1) - ys * (sc * n - c1 * s1) + s1 * (sc * y1 - yc * s1)) / det;
            const double d   = (ss * (cc * y1 - yc * c1) - sc * (sc * y1 - yc * s1) + ys * (sc * c1 - cc * s1)) / det;
            double       residual = 0.0;
            for (std::size_t i = 0; i < count; ++i) {
                const double s = std::sin(2.0 * pi * cycles * static_cast<double>(i));
                const double c = std::cos(2.0 * pi * cycles * static_cast<double>(i));
                const double e = y[first + i] - (a * s + b * c + d);
                residual += e * e;
            }
            return {std::sqrt(a * a + b * b), std::atan2(b, a), std::sqrt(residual / static_cast<double>(count))};
        }

        /// DspTap's fit_sine_tracked (analysis/sine_analysis.h at 4b30a02): the frequency refined
        /// four times from the phase each half's fit finds, then the whole fitted.
        inline sine_fit fit_sine_tracked(const std::vector<double>& y, double guess) {
            double            f    = guess;
            const std::size_t half = y.size() / 2;
            for (int iter = 0; iter < 4; ++iter) {
                const sine_fit a         = fit_sine(y, 0, half, f);
                const sine_fit b         = fit_sine(y, half, half, f);
                const double   predicted = a.phase + 2.0 * pi * f * static_cast<double>(half);
                const double   dphi      = std::remainder(b.phase - predicted, 2.0 * pi);
                f += dphi / (2.0 * pi * static_cast<double>(half));
            }
            return fit_sine(y, 0, y.size(), f);
        }

        /// The SNR of a fit in dB: the sine's power over the residual's.
        inline double snr_db(const sine_fit& f) {
            return 10.0 * std::log10(0.5 * f.amplitude * f.amplitude / (f.residual_rms * f.residual_rms));
        }

    } // namespace async_fit
} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_ASYNC_SINE_FIT_H
