/// @file analysis.h
/// @brief The battery's measurement instruments: a least-squares sine fit, with its frequency
/// tracked or fixed, and the joint fit of a comb of tones with its program-weighted SNR.
//
// Copyright 2026 Timothy Place
//
// Carried from DspTap's include/tap/dsp/analysis/sine_analysis.h and multitone_analysis.h
// (NOTICE.md), their arithmetic in the same order, so a number measured here is the number
// DspTap's instrument gave on the same samples. What a converter's battery states about its own
// output (its SNR on a tone, its imaging and aliasing products, its program-weighted SNR) is
// measured with these.
//
// A range is anything with data() and size() over float, double, std::int16_t or std::int32_t.
// A floating sample is read as it is; an integer sample as its Q0.15 or Q0.31 fraction, which a
// double holds exactly.

#ifndef CATENAE_TESTS_SUPPORT_CATENAE_TEST_ANALYSIS_H
#define CATENAE_TESTS_SUPPORT_CATENAE_TEST_ANALYSIS_H

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <utility>
#include <vector>

namespace catenae_test {

    namespace analysis {

        constexpr double pi = 3.14159265358979323846;

        /// A power ratio in dB.
        inline double power_db(double ratio) {
            return 10.0 * std::log10(ratio);
        }

        /// A contiguous run of samples, read only: what the instruments take apart in halves.
        template <typename S>
        struct view {
            const S*    data;
            std::size_t size;

            const S& operator[](std::size_t i) const {
                return data[i];
            }

            view first(std::size_t count) const {
                return view{data, count};
            }

            view subspan(std::size_t offset) const {
                return view{data + offset, size - offset};
            }
        };

        /// The sample type of a range.
        template <typename R>
        using range_sample_t = std::remove_cv_t<std::remove_pointer_t<decltype(std::declval<const R&>().data())>>;

        /// The range as a view.
        template <typename R>
        view<range_sample_t<R>> as_view(const R& x) {
            return view<range_sample_t<R>>{x.data(), static_cast<std::size_t>(x.size())};
        }

        template <typename S>
        view<S> as_view(const view<S>& x) {
            return x;
        }

        /// One sample as a double in the instrument's units: a floating sample as it is, an
        /// integer sample as its exact Q0.15 or Q0.31 fraction.
        template <typename S>
        constexpr double to_fraction(S v) noexcept {
            static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value
                              || std::is_same<S, std::int16_t>::value || std::is_same<S, std::int32_t>::value,
                          "an instrument reads float, double, int16_t (Q0.15) or int32_t (Q0.31)");
            if constexpr (std::is_floating_point<S>::value) {
                return static_cast<double>(v);
            }
            else {
                constexpr double unit = 1.0 / static_cast<double>(std::int64_t{1} << (8 * sizeof(S) - 1));
                return static_cast<double>(v) * unit;
            }
        }

        /// A least-squares sine a sin(w i) + b cos(w i) + c.
        struct sine_fit {
            double amplitude    = 0.0; ///< sqrt(a^2 + b^2)
            double phase        = 0.0; ///< atan2(b, a)
            double dc           = 0.0; ///< c
            double residual_rms = 0.0; ///< what the fit leaves
            double freq_norm    = 0.0; ///< the frequency fitted at, in cycles per sample
        };

        /// Fits x[i] ~ a sin(w i) + b cos(w i) + c by least squares (the 3 x 3 normal equations) at
        /// `freq_norm` cycles per sample, and measures the residual. The fit is reported for
        /// x * 2^exponent.
        template <typename S>
        sine_fit fit_sine(view<S> xs, double freq_norm, int exponent = 0) {
            const double w       = 2.0 * pi * freq_norm;
            double       m[3][3] = {{0, 0, 0}, {0, 0, 0}, {0, 0, 0}};
            double       rhs[3]  = {0, 0, 0};
            for (std::size_t i = 0; i < xs.size; ++i) {
                const double s        = std::sin(w * static_cast<double>(i));
                const double c        = std::cos(w * static_cast<double>(i));
                const double basis[3] = {s, c, 1.0};
                for (std::size_t r = 0; r < 3; ++r) {
                    for (std::size_t q = 0; q < 3; ++q) {
                        m[r][q] += basis[r] * basis[q];
                    }
                    rhs[r] += basis[r] * to_fraction(xs[i]);
                }
            }
            // Gaussian elimination with partial pivoting.
            std::size_t order[3] = {0, 1, 2};
            for (std::size_t col = 0; col < 3; ++col) {
                std::size_t piv = col;
                for (std::size_t r = col + 1; r < 3; ++r) {
                    if (std::abs(m[order[r]][col]) > std::abs(m[order[piv]][col])) {
                        piv = r;
                    }
                }
                std::swap(order[col], order[piv]);
                const std::size_t p = order[col];
                for (std::size_t r = col + 1; r < 3; ++r) {
                    const std::size_t rr = order[r];
                    const double      f  = m[rr][col] / m[p][col];
                    for (std::size_t q = col; q < 3; ++q) {
                        m[rr][q] -= f * m[p][q];
                    }
                    rhs[rr] -= f * rhs[p];
                }
            }
            double sol[3] = {0, 0, 0};
            for (std::size_t col = 3; col-- > 0;) {
                const std::size_t p = order[col];
                double            v = rhs[p];
                for (std::size_t q = col + 1; q < 3; ++q) {
                    v -= m[p][q] * sol[q];
                }
                sol[col] = v / m[p][col];
            }
            sine_fit fit;
            fit.amplitude = std::hypot(sol[0], sol[1]);
            fit.phase     = std::atan2(sol[1], sol[0]);
            fit.dc        = sol[2];
            double sq     = 0.0;
            for (std::size_t i = 0; i < xs.size; ++i) {
                const double s = std::sin(w * static_cast<double>(i));
                const double c = std::cos(w * static_cast<double>(i));
                const double r = to_fraction(xs[i]) - (sol[0] * s + sol[1] * c + sol[2]);
                sq += r * r;
            }
            fit.residual_rms = std::sqrt(sq / static_cast<double>(xs.size));
            fit.freq_norm    = freq_norm;
            if (exponent != 0) {
                const double k = std::ldexp(1.0, exponent);
                fit.amplitude *= k;
                fit.dc *= k;
                fit.residual_rms *= k;
            }
            return fit;
        }

        /// fit_sine over any range.
        template <typename R, typename = decltype(std::declval<const R&>().data())>
        sine_fit fit_sine(const R& x, double freq_norm, int exponent = 0) {
            return fit_sine(analysis::as_view(x), freq_norm, exponent);
        }

        /// Like fit_sine, but refines the frequency first, in four rounds that compare the fitted
        /// phase of the window's two halves. A converter's rate estimate converges asymptotically,
        /// so the end of a run can sit a fraction of a ppm off the nominal ratio; a fit at a fixed
        /// frequency would book that offset as residual. Tracking the fundamental is what a THD
        /// analyser does.
        template <typename S>
        sine_fit fit_sine_tracked(view<S> xs, double freq_norm_guess, int exponent = 0) {
            double            f    = freq_norm_guess;
            const std::size_t half = xs.size / 2;
            for (int iter = 0; iter < 4; ++iter) {
                const sine_fit a = fit_sine(xs.first(half), f); // the phases do not depend on the exponent
                const sine_fit b = fit_sine(xs.subspan(half), f);
                // b.phase is relative to the second half's start; predict it from a.
                const double two_pi    = 2.0 * pi;
                const double predicted = a.phase + two_pi * f * static_cast<double>(half);
                const double dphi      = std::remainder(b.phase - predicted, two_pi);
                f += dphi / (two_pi * static_cast<double>(half));
            }
            return fit_sine(xs, f, exponent);
        }

        /// fit_sine_tracked over any range.
        template <typename R, typename = decltype(std::declval<const R&>().data())>
        sine_fit fit_sine_tracked(const R& x, double freq_norm_guess, int exponent = 0) {
            return fit_sine_tracked(analysis::as_view(x), freq_norm_guess, exponent);
        }

        /// A fitted sine's power over its residual's, in dB.
        inline double snr_db(const sine_fit& f) {
            return power_db((f.amplitude * f.amplitude * 0.5) / (f.residual_rms * f.residual_rms));
        }

        /// A comb of tones, spaced by a constant ratio, pink in amplitude.
        struct tone_comb {
            std::vector<double> freq_hz;   ///< spaced by a constant ratio
            std::vector<double> amplitude; ///< pink: a ~ 1 / sqrt(f), scaled so they sum to the peak
            std::vector<double> phase;     ///< a golden-angle sequence: a bounded crest

            /// `k` tones from `f_lo` to `f_hi` whose amplitudes sum to `peak_sum`, so their sum
            /// cannot pass it in the worst alignment of their phases.
            static tone_comb pink(std::size_t k, double f_lo, double f_hi, double peak_sum) {
                tone_comb c;
                double    sum = 0.0;
                for (std::size_t i = 0; i < k; ++i) {
                    const double f = f_lo * std::pow(f_hi / f_lo, static_cast<double>(i) / static_cast<double>(k - 1));
                    c.freq_hz.push_back(f);
                    c.amplitude.push_back(1.0 / std::sqrt(f / f_lo));
                    c.phase.push_back(2.0 * pi * 0.6180339887498949 * static_cast<double>(i * i));
                    sum += c.amplitude.back();
                }
                for (auto& a : c.amplitude) {
                    a *= peak_sum / sum;
                }
                return c;
            }

            /// The comb's value at frame `i` of a stream at `fs`.
            double sample_at(std::uint64_t i, double fs) const {
                double v = 0.0;
                for (std::size_t k = 0; k < freq_hz.size(); ++k) {
                    v += amplitude[k] * std::sin(2.0 * pi * freq_hz[k] / fs * static_cast<double>(i) + phase[k]);
                }
                return v;
            }
        };

        /// a sin + b cos at a fixed frequency, with no DC term (the joint fit models DC).
        struct tone_fit {
            double a = 0.0;
            double b = 0.0;

            double power() const {
                return 0.5 * (a * a + b * b);
            }
        };

        /// The fit of one tone at `freq_norm` cycles per sample.
        inline tone_fit fit_tone_fixed(view<double> x, double freq_norm) {
            const double w  = 2.0 * pi * freq_norm;
            double       ss = 0.0;
            double       sc = 0.0;
            double       cc = 0.0;
            double       rs = 0.0;
            double       rc = 0.0;
            for (std::size_t i = 0; i < x.size; ++i) {
                const double s = std::sin(w * static_cast<double>(i));
                const double c = std::cos(w * static_cast<double>(i));
                ss += s * s;
                sc += s * c;
                cc += c * c;
                rs += s * x[i];
                rc += c * x[i];
            }
            const double det = ss * cc - sc * sc;
            tone_fit     f;
            f.a = (rs * cc - rc * sc) / det;
            f.b = (rc * ss - rs * sc) / det;
            return f;
        }

        /// A tone's frequency refined by the fitted phase of the window's two halves
        /// (fit_sine_tracked's method, without a DC term).
        inline double track_tone_freq(view<double> x, double freq_norm) {
            double            f    = freq_norm;
            const std::size_t half = x.size / 2;
            for (int iter = 0; iter < 4; ++iter) {
                const tone_fit a         = fit_tone_fixed(x.first(half), f);
                const tone_fit b         = fit_tone_fixed(x.subspan(half), f);
                const double   two_pi    = 2.0 * pi;
                const double   predicted = std::atan2(a.b, a.a) + two_pi * f * static_cast<double>(half);
                const double   dphi      = std::remainder(std::atan2(b.b, b.a) - predicted, two_pi);
                f += dphi / (two_pi * static_cast<double>(half));
            }
            return f;
        }

        /// DspTap's solve_dense: Gaussian elimination with partial pivoting, n x n, `m` by rows.
        /// A singular system is not trapped: `out` receives what the division gives.
        inline void solve_dense(std::vector<double>& m, std::vector<double>& rhs, std::vector<double>& out,
                                std::size_t n) {
            for (std::size_t col = 0; col < n; ++col) {
                std::size_t piv = col;
                for (std::size_t r = col + 1; r < n; ++r) {
                    if (std::abs(m[r * n + col]) > std::abs(m[piv * n + col])) {
                        piv = r;
                    }
                }
                if (piv != col) {
                    std::swap_ranges(m.begin() + static_cast<std::ptrdiff_t>(col * n),
                                     m.begin() + static_cast<std::ptrdiff_t>(col * n + n),
                                     m.begin() + static_cast<std::ptrdiff_t>(piv * n));
                    std::swap(rhs[col], rhs[piv]);
                }
                for (std::size_t r = col + 1; r < n; ++r) {
                    const double f = m[r * n + col] / m[col * n + col];
                    for (std::size_t q = col; q < n; ++q) {
                        m[r * n + q] -= f * m[col * n + q];
                    }
                    rhs[r] -= f * rhs[col];
                }
            }
            for (std::size_t col = n; col-- > 0;) {
                double v = rhs[col];
                for (std::size_t q = col + 1; q < n; ++q) {
                    v -= m[col * n + q] * out[q];
                }
                out[col] = v / m[col * n + col];
            }
        }

        /// The joint least-squares fit of every tone at once (2K unknowns and DC, by the normal
        /// equations): writes each tone's fit and returns the power the model leaves. Fitting and
        /// subtracting one tone at a time is not enough: 24 tones on a rectangular window leak
        /// into each other far above the floors being measured. DC is a column of the model, not
        /// the mean removed beforehand: a finite window of tones has a mean of its own.
        inline double joint_fit_residual_power(view<double> x, const std::vector<double>& nus,
                                               std::vector<tone_fit>& fits) {
            const std::size_t   k  = nus.size();
            const std::size_t   n2 = 2 * k + 1;
            std::vector<double> ata(n2 * n2, 0.0);
            std::vector<double> aty(n2, 0.0);
            std::vector<double> basis(n2);
            std::vector<double> sol(n2);
            for (std::size_t i = 0; i < x.size; ++i) {
                for (std::size_t t = 0; t < k; ++t) {
                    const double w   = 2.0 * pi * nus[t] * static_cast<double>(i);
                    basis[2 * t]     = std::sin(w);
                    basis[2 * t + 1] = std::cos(w);
                }
                basis[n2 - 1] = 1.0;
                for (std::size_t r = 0; r < n2; ++r) {
                    for (std::size_t q = r; q < n2; ++q) {
                        ata[r * n2 + q] += basis[r] * basis[q];
                    }
                    aty[r] += basis[r] * x[i];
                }
            }
            for (std::size_t r = 0; r < n2; ++r) {
                for (std::size_t q = 0; q < r; ++q) {
                    ata[r * n2 + q] = ata[q * n2 + r];
                }
            }
            solve_dense(ata, aty, sol, n2);
            for (std::size_t t = 0; t < k; ++t) {
                fits[t] = tone_fit{sol[2 * t], sol[2 * t + 1]};
            }
            double resid = 0.0;
            for (std::size_t i = 0; i < x.size; ++i) {
                double model = sol[n2 - 1]; // DC: modelled out, in neither bucket
                for (std::size_t t = 0; t < k; ++t) {
                    const double w = 2.0 * pi * nus[t] * static_cast<double>(i);
                    model += sol[2 * t] * std::sin(w) + sol[2 * t + 1] * std::cos(w);
                }
                const double r = x[i] - model;
                resid += r * r;
            }
            return resid / static_cast<double>(x.size);
        }

        /// The program-weighted SNR: the fitted tones' power over the power of what is left when
        /// every tone is subtracted (aliases, the servo's modulation, noise, all of it).
        ///
        /// The comb is made at physical frequencies, so the converted tones sit at freq_hz / fs_out
        /// whatever the clocks' offset. At these levels a fit's frequency must be exact to about
        /// 1e-9, so a converter's settling residual is estimated from the data: a joint fit at the
        /// nominal ratio, each tone tracked again against the residual and itself, the implied
        /// ratios pooled with the weight (amplitude x frequency)^2, since a tone's phase drift
        /// over the window grows with its frequency, and a joint fit at the pooled ratio; twice.
        template <typename R>
        double program_weighted_snr_db(const R& tail, const tone_comb& comb, double fs_out) {
            const auto          ts = analysis::as_view(tail);
            std::vector<double> work(ts.size);
            for (std::size_t i = 0; i < ts.size; ++i) {
                work[i] = to_fraction(ts[i]);
            }
            const view<double>  samples{work.data(), work.size()};
            const std::size_t   k = comb.freq_hz.size();
            std::vector<double> nus(k);
            for (std::size_t t = 0; t < k; ++t) {
                nus[t] = comb.freq_hz[t] / fs_out;
            }
            std::vector<tone_fit> fits(k);
            joint_fit_residual_power(samples, nus, fits);

            std::vector<double> lone(work.size());
            double              resid_power = 0.0;
            for (int round = 0; round < 2; ++round) {
                std::vector<double> resid(work);
                for (std::size_t i = 0; i < work.size(); ++i) {
                    double model = 0.0;
                    for (std::size_t t = 0; t < k; ++t) {
                        const double w = 2.0 * pi * nus[t] * static_cast<double>(i);
                        model += fits[t].a * std::sin(w) + fits[t].b * std::cos(w);
                    }
                    resid[i] -= model;
                }
                double rho_num = 0.0;
                double rho_den = 0.0;
                for (std::size_t t = 0; t < k; ++t) {
                    const double w = 2.0 * pi * nus[t];
                    for (std::size_t i = 0; i < lone.size(); ++i) {
                        lone[i] = resid[i] + fits[t].a * std::sin(w * static_cast<double>(i))
                                  + fits[t].b * std::cos(w * static_cast<double>(i));
                    }
                    const double refined = track_tone_freq(view<double>{lone.data(), lone.size()}, nus[t]);
                    const double wt      = comb.amplitude[t] * nus[t];
                    rho_num += wt * wt * (refined / nus[t]);
                    rho_den += wt * wt;
                }
                const double rho = rho_num / rho_den;
                for (std::size_t t = 0; t < k; ++t) {
                    nus[t] *= rho;
                }
                resid_power = joint_fit_residual_power(samples, nus, fits);
            }
            double signal = 0.0;
            for (const auto& f : fits) {
                signal += f.power();
            }
            return power_db(signal / resid_power);
        }

    } // namespace analysis

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_CATENAE_TEST_ANALYSIS_H
