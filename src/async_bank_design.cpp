/// @file async_bank_design.cpp
/// @brief The asynchronous converter's bank designer: a Kaiser-windowed sinc prototype, plain or
/// image-compensated, in double (PLAN.md 7.1: design-time arithmetic, compiled once).
// Copyright 2026 Timothy Place and the catenae contributors
//
// Carried from DspTap's kaiser.h at 4b30a02 (NOTICE.md): kaiser_beta, sinc, design_prototype,
// solve_dense and design_prototype_compensated, their arithmetic in the same order so that a
// table is SampleRateTap's bit for bit (CAT-ASYNC-BANK-001). Changed: the std::vectors are the
// caller's workspace; std::numbers::pi is the literal it names; the band edges arrive checked, as
// fractions of the rate. The window is Kaiser's ("Nonrecursive digital filter design using the
// I0-sinh window function", 1974).
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>

#include "bessel_i0.h"
#include "catenae/async_bank.h"
#include "catenae/expected.h"
#include "catenae/span.h"

namespace catenae {
    inline namespace CATENAE_ABI {
        namespace detail {

            namespace {

                constexpr double k_async_pi = 3.141592653589793238462643383279502884;

                /// The highest attenuation a bank is designed for, in dB.
                constexpr double k_async_max_attenuation = 200.0;

                /// The compensated design's grid, probes and largest series (DspTap's).
                constexpr std::size_t k_async_grid   = 1001;
                constexpr std::size_t k_async_probe  = 24;
                constexpr std::size_t k_async_series = 15;

                bool async_finite_double(double x) noexcept {
                    return x <= std::numeric_limits<double>::max() && x >= -std::numeric_limits<double>::max();
                }

                /// Kaiser's beta for a stopband of `atten_db` (DspTap's kaiser_beta).
                double async_kaiser_beta(double atten_db) noexcept {
                    if (atten_db > 50.0) {
                        return 0.1102 * (atten_db - 8.7);
                    }
                    if (atten_db > 21.0) {
                        return 0.5842 * std::pow(atten_db - 21.0, 0.4) + 0.07886 * (atten_db - 21.0);
                    }
                    return 0.0;
                }

                /// sin(pi x) / (pi x), 1 near 0 (DspTap's sinc).
                double async_sinc(double x) noexcept {
                    if (std::abs(x) < 1e-12) {
                        return 1.0;
                    }
                    const double px = k_async_pi * x;
                    return std::sin(px) / px;
                }

                /// A ratio as a double, rounded once.
                double async_value(ratio r) noexcept {
                    return static_cast<double>(r.up) / static_cast<double>(r.down);
                }

                /// DspTap's design_prototype: the windowed sinc, its gain `phases` at DC.
                void async_plain(span<double> h, std::size_t num_phases, double cutoff_norm, double beta) noexcept {
                    const std::size_t n       = h.size();
                    const double      center  = 0.5 * static_cast<double>(n - 1);
                    const double      i0_beta = bessel_i0(beta);
                    double            sum     = 0.0;
                    for (std::size_t i = 0; i < n; ++i) {
                        const std::size_t mirror = n - 1 - i;
                        if (mirror < i) {
                            h[i] = h[mirror];
                            continue;
                        }
                        const double u = (static_cast<double>(i) - center) / center;
                        h[i]           = bessel_i0(beta * std::sqrt(std::max(0.0, 1.0 - u * u)));
                    }
                    for (std::size_t i = 0; i < n; ++i) {
                        const double t = (static_cast<double>(i) - center) / static_cast<double>(num_phases);
                        const double w = h[i] / i0_beta;
                        h[i]           = cutoff_norm * async_sinc(cutoff_norm * t) * w;
                        sum += h[i];
                    }
                    const double gain = static_cast<double>(num_phases) / sum;
                    for (std::size_t i = 0; i < n; ++i) {
                        h[i] *= gain;
                    }
                }

                /// DspTap's solve_dense: Gaussian elimination with partial pivoting, n x n.
                void async_solve(double* m, double* rhs, double* out, std::size_t n) noexcept {
                    for (std::size_t col = 0; col < n; ++col) {
                        std::size_t piv = col;
                        for (std::size_t r = col + 1; r < n; ++r) {
                            if (std::abs(m[r * n + col]) > std::abs(m[piv * n + col])) {
                                piv = r;
                            }
                        }
                        if (piv != col) {
                            std::swap_ranges(m + col * n, m + col * n + n, m + piv * n);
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

                /// The compensated design's scratch, carved from the caller's workspace.
                struct async_scratch {
                    double* window; ///< n
                    double* fine;   ///< n
                    double* target; ///< k_async_grid
                    double* probe;  ///< k_async_probe
                    double* a;      ///< the series, up to k_async_series
                    double* nm;     ///< the normal matrix, k_async_series squared
                    double* rhs;    ///< k_async_series
                    double* basis;  ///< k_async_series
                    double* cs;     ///< k_async_series
                    double* sn;     ///< k_async_series
                };

                /// DspTap's fit_cosine_series: the weighted least-squares fit of 1/sinc(f) by M + 1
                /// cosines, the passband weighted 1e4 in amplitude.
                void async_fit(const async_scratch& s, std::size_t big_m, double passband_norm) noexcept {
                    const std::size_t m1 = big_m + 1;
                    for (std::size_t i = 0; i < m1 * m1; ++i) {
                        s.nm[i] = 0.0;
                    }
                    for (std::size_t i = 0; i < m1; ++i) {
                        s.rhs[i] = 0.0;
                    }
                    for (std::size_t g = 0; g < k_async_grid; ++g) {
                        const double f  = 0.5 * static_cast<double>(g) / static_cast<double>(k_async_grid - 1);
                        const double w2 = f <= passband_norm + 0.02 ? 1e8 : 1.0;
                        const double c1 = std::cos(2.0 * k_async_pi * f);
                        s.basis[0]      = 1.0;
                        if (big_m >= 1) {
                            s.basis[1] = c1;
                        }
                        for (std::size_t m = 2; m <= big_m; ++m) {
                            s.basis[m] = 2.0 * c1 * s.basis[m - 1] - s.basis[m - 2];
                        }
                        for (std::size_t r = 0; r <= big_m; ++r) {
                            for (std::size_t q = 0; q <= big_m; ++q) {
                                s.nm[r * m1 + q] += w2 * s.basis[r] * s.basis[q];
                            }
                            s.rhs[r] += w2 * s.basis[r] * s.target[g];
                        }
                    }
                    async_solve(s.nm, s.rhs, s.a, m1);
                }

                /// DspTap's build: the series of shifted sincs, windowed, through the rectangle of L
                /// samples, normalised to a gain of L at DC.
                void async_build(const async_scratch& s, span<double> h, std::size_t big_l, std::size_t n,
                                 std::size_t big_m, double cutoff_norm, double beta) noexcept {
                    const std::size_t nc      = n + big_l - 1;
                    const double      center  = 0.5 * static_cast<double>(n);
                    const double      i0_beta = bessel_i0(beta);
                    for (std::size_t m = 0; m <= big_m; ++m) {
                        s.cs[m] = std::cos(k_async_pi * cutoff_norm * static_cast<double>(m));
                        s.sn[m] = std::sin(k_async_pi * cutoff_norm * static_cast<double>(m));
                    }
                    const double step   = k_async_pi * cutoff_norm / static_cast<double>(big_l);
                    const double step_c = std::cos(step);
                    const double step_s = std::sin(step);
                    double       ang_s  = 0.0;
                    double       ang_c  = 1.0;
                    for (std::size_t i = 0; i < n; ++i) {
                        const double t = (static_cast<double>(i) - center) / static_cast<double>(big_l);
                        if (i % 4096 == 0) {
                            ang_s = std::sin(k_async_pi * cutoff_norm * t);
                            ang_c = std::cos(k_async_pi * cutoff_norm * t);
                        }
                        const auto shifted_sinc = [&](double dm, double sin_shift, double cos_shift) noexcept {
                            const double x = cutoff_norm * (t - dm);
                            if (std::abs(x) < 1e-12) {
                                return 1.0;
                            }
                            return (ang_s * cos_shift - ang_c * sin_shift) / (k_async_pi * x);
                        };
                        double v = s.a[0] * cutoff_norm * shifted_sinc(0.0, 0.0, 1.0);
                        for (std::size_t m = 1; m <= big_m; ++m) {
                            const double dm = static_cast<double>(m);
                            v += 0.5 * s.a[m] * cutoff_norm
                                 * (shifted_sinc(dm, s.sn[m], s.cs[m]) + shifted_sinc(-dm, -s.sn[m], s.cs[m]));
                        }
                        s.fine[i]           = v * s.window[i] / i0_beta;
                        const double next_s = ang_s * step_c + ang_c * step_s;
                        ang_c               = ang_c * step_c - ang_s * step_s;
                        ang_s               = next_s;
                    }
                    double run = 0.0;
                    for (std::size_t i = 0; i < nc; ++i) {
                        run += i < n ? s.fine[i] : 0.0;
                        if (i >= big_l) {
                            run -= s.fine[i - big_l];
                        }
                        h[i] = run / static_cast<double>(big_l);
                    }
                    for (std::size_t i = nc; i < h.size(); ++i) {
                        h[i] = 0.0;
                    }
                    double sum = 0.0;
                    for (std::size_t i = 0; i < nc; ++i) {
                        sum += h[i];
                    }
                    const double gain = static_cast<double>(big_l) / sum;
                    for (std::size_t i = 0; i < nc; ++i) {
                        h[i] *= gain;
                    }
                }

                /// DspTap's design_prototype_compensated: fit, build, probe the passband, correct the
                /// target by what the probes found, fit and build again.
                void async_compensated(span<double> h, span<double> work, std::size_t num_phases, double cutoff_norm,
                                       double beta, double passband_norm) noexcept {
                    const std::size_t big_l = num_phases;
                    const std::size_t total = h.size() / big_l;
                    const std::size_t td    = total - 1;
                    const std::size_t n     = big_l * td;
                    const std::size_t nc    = n + big_l - 1;
                    const std::size_t big_m = std::min<std::size_t>(14, (td - 1) / 5);

                    double*       w = work.data();
                    async_scratch s{};
                    s.window = w;
                    s.fine   = w + n;
                    s.target = w + 2 * n;
                    s.probe  = s.target + k_async_grid;
                    s.a      = s.probe + k_async_probe;
                    s.nm     = s.a + k_async_series;
                    s.rhs    = s.nm + k_async_series * k_async_series;
                    s.basis  = s.rhs + k_async_series;
                    s.cs     = s.basis + k_async_series;
                    s.sn     = s.cs + k_async_series;
                    for (std::size_t i = 0; i < k_async_series; ++i) {
                        s.a[i] = 0.0;
                    }

                    {
                        const double center = 0.5 * static_cast<double>(n);
                        for (std::size_t i = 0; i < n; ++i) {
                            if (i > 0 && n - i < i) {
                                s.window[i] = s.window[n - i];
                                continue;
                            }
                            const double u = (static_cast<double>(i) - center) / center;
                            s.window[i]    = bessel_i0(beta * std::sqrt(std::max(0.0, 1.0 - u * u)));
                        }
                    }
                    for (std::size_t g = 0; g < k_async_grid; ++g) {
                        const double f  = 0.5 * static_cast<double>(g) / static_cast<double>(k_async_grid - 1);
                        const double pf = k_async_pi * f;
                        s.target[g]     = f < 1e-9 ? 1.0 : pf / std::sin(pf);
                    }

                    async_fit(s, big_m, passband_norm);
                    async_build(s, h, big_l, n, big_m, cutoff_norm, beta);
                    const double center = 0.5 * static_cast<double>(nc);
                    for (std::size_t j = 0; j < k_async_probe; ++j) {
                        const double f =
                            passband_norm * static_cast<double>(j + 1) / static_cast<double>(k_async_probe);
                        const double th   = 2.0 * k_async_pi * f / static_cast<double>(big_l);
                        const double th_c = std::cos(th);
                        const double th_s = std::sin(th);
                        double       rc   = std::cos(th * -center);
                        double       rs   = std::sin(th * -center);
                        double       acc  = 0.0;
                        for (std::size_t i = 0; i < nc; ++i) {
                            acc += h[i] * rc;
                            const double nrc = rc * th_c - rs * th_s;
                            rs               = rs * th_c + rc * th_s;
                            rc               = nrc;
                        }
                        s.probe[j] = std::abs(acc) / static_cast<double>(big_l);
                    }
                    for (std::size_t g = 0; g < k_async_grid; ++g) {
                        const double f = 0.5 * static_cast<double>(g) / static_cast<double>(k_async_grid - 1);
                        if (f > passband_norm) {
                            continue;
                        }
                        const double x = f / passband_norm * static_cast<double>(k_async_probe) - 1.0;
                        double       d = 0.0;
                        if (x <= 0.0) {
                            d = s.probe[0];
                        }
                        else if (x >= static_cast<double>(k_async_probe - 1)) {
                            d = s.probe[k_async_probe - 1];
                        }
                        else {
                            const auto   j  = static_cast<std::size_t>(x);
                            const double fr = x - static_cast<double>(j);
                            d               = s.probe[j] * (1.0 - fr) + s.probe[j + 1] * fr;
                        }
                        s.target[g] /= std::max(d, 0.5);
                    }
                    async_fit(s, big_m, passband_norm);
                    async_build(s, h, big_l, n, big_m, cutoff_norm, beta);
                }

            } // namespace

            expected<async_bank_request, status> async_bank_checked(const async_bank_spec& spec,
                                                                    std::size_t            taps) noexcept {
                if (spec.passband.down == 0 || spec.stopband.down == 0 || !async_finite_double(spec.attenuation_db)
                    || (spec.image_zeros && taps < 8)) {
                    return unexpected(status::invalid_argument);
                }
                const ratio sum = spec.passband + spec.stopband;
                if (spec.passband.up == 0 || spec.stopband <= spec.passband || spec.stopband > ratio{1, 1}
                    || sum > ratio{1, 1} || spec.attenuation_db < 0.0
                    || spec.attenuation_db > k_async_max_attenuation) {
                    return unexpected(status::out_of_range);
                }
                return async_bank_request{async_value(sum), async_value(spec.passband), spec.attenuation_db,
                                          spec.image_zeros};
            }

            void async_bank_prototype(const async_bank_request& request, std::size_t phases, span<double> h,
                                      span<double> work) noexcept {
                const double beta = async_kaiser_beta(request.attenuation_db);
                if (request.image_zeros) {
                    async_compensated(h, work, phases, request.cutoff, beta, request.passband);
                }
                else {
                    async_plain(h, phases, request.cutoff, beta);
                }
            }

        } // namespace detail
    } // namespace CATENAE_ABI
} // namespace catenae
