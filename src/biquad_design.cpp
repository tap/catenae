/// @file biquad_design.cpp
/// @brief The recursive designers: the cookbook's sections, the Butterworth's, and their group
/// delay, in double (PLAN.md 7.1: design-time arithmetic, compiled once).
// Copyright 2026 Timothy Place and the catenae contributors
//
// The cookbook's formulas are Bristow-Johnson's ("Cookbook formulae for audio EQ biquad filter
// coefficients"), with 1 - cos w0 written as 2 sin^2(w0 / 2) and 1 + cos w0 as 2 cos^2(w0 / 2):
// the same numbers in exact arithmetic, without the cancellation that costs a low-frequency
// low-pass its precision. The Butterworth's sections and both group-delay functions are carried
// from DspTap at b26a7db (butterworth.h's design_butterworth_lowpass and
// butterworth_latency_deviation, iir_design.h's sections_group_delay; NOTICE.md).
#include "catenae/biquad_design.h"

#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <limits>

#include "catenae/expected.h"
#include "catenae/span.h"
#include "catenae/stage_traits.h"

namespace catenae {
    inline namespace CATENAE_ABI {
        namespace detail {

            namespace {

                constexpr double k_pi = 3.141592653589793238462643383279502884;

                /// The grid both latency scans use: 1,024 intervals.
                constexpr int k_grid = 1024;

                bool finite(double x) noexcept {
                    return x <= std::numeric_limits<double>::max() && x >= -std::numeric_limits<double>::max();
                }

                /// Whether the response reads its gain.
                bool has_gain(biquad_response r) noexcept {
                    return r == biquad_response::peaking || r == biquad_response::low_shelf
                           || r == biquad_response::high_shelf;
                }

                /// The row b0, b1, b2, a1, a2 from the unnormalised six.
                biquad_row<double> normalised(double b0, double b1, double b2, double a0, double a1,
                                              double a2) noexcept {
                    return {b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0};
                }

                /// The frequency a response's nominal latency is read at.
                double reference_frequency(const biquad_spec& spec) noexcept {
                    if (spec.response == biquad_response::highpass) {
                        return 0.5;
                    }
                    if (spec.response == biquad_response::bandpass_skirt
                        || spec.response == biquad_response::bandpass_peak) {
                        return spec.frequency;
                    }
                    return 0.0;
                }

                /// Whether a response's deviation is read over every frequency.
                bool passes_everywhere(biquad_response r) noexcept {
                    return r == biquad_response::allpass || has_gain(r);
                }

            } // namespace

            expected<biquad_row<double>, status> cookbook_section(const biquad_spec& spec, double low) noexcept {
                if (!finite(spec.frequency) || !finite(spec.q) || !(spec.q > 0.0)
                    || (has_gain(spec.response) && !finite(spec.gain_db))) {
                    return unexpected(status::invalid_argument);
                }
                if (spec.frequency < low || spec.frequency > 0.5 - low) {
                    return unexpected(status::out_of_range);
                }
                const double w0    = 2.0 * k_pi * spec.frequency;
                const double cs    = std::cos(w0);
                const double alpha = std::sin(w0) / (2.0 * spec.q);
                const double sh    = std::sin(k_pi * spec.frequency);
                const double ch    = std::cos(k_pi * spec.frequency);
                const double omc   = 2.0 * sh * sh; // 1 - cos w0
                const double opc   = 2.0 * ch * ch; // 1 + cos w0
                switch (spec.response) {
                case biquad_response::lowpass:
                    return normalised(omc / 2.0, omc, omc / 2.0, 1.0 + alpha, -2.0 * cs, 1.0 - alpha);
                case biquad_response::highpass:
                    return normalised(opc / 2.0, -opc, opc / 2.0, 1.0 + alpha, -2.0 * cs, 1.0 - alpha);
                case biquad_response::bandpass_skirt:
                    return normalised(spec.q * alpha, 0.0, -spec.q * alpha, 1.0 + alpha, -2.0 * cs, 1.0 - alpha);
                case biquad_response::bandpass_peak:
                    return normalised(alpha, 0.0, -alpha, 1.0 + alpha, -2.0 * cs, 1.0 - alpha);
                case biquad_response::notch:
                    return normalised(1.0, -2.0 * cs, 1.0, 1.0 + alpha, -2.0 * cs, 1.0 - alpha);
                case biquad_response::allpass:
                    return normalised(1.0 - alpha, -2.0 * cs, 1.0 + alpha, 1.0 + alpha, -2.0 * cs, 1.0 - alpha);
                case biquad_response::peaking: {
                    const double a = std::pow(10.0, spec.gain_db / 40.0);
                    return normalised(1.0 + alpha * a, -2.0 * cs, 1.0 - alpha * a, 1.0 + alpha / a, -2.0 * cs,
                                      1.0 - alpha / a);
                }
                case biquad_response::low_shelf: {
                    const double a  = std::pow(10.0, spec.gain_db / 40.0);
                    const double sa = 2.0 * std::sqrt(a) * alpha;
                    return normalised(a * ((a + 1.0) - (a - 1.0) * cs + sa), 2.0 * a * ((a - 1.0) - (a + 1.0) * cs),
                                      a * ((a + 1.0) - (a - 1.0) * cs - sa), (a + 1.0) + (a - 1.0) * cs + sa,
                                      -2.0 * ((a - 1.0) + (a + 1.0) * cs), (a + 1.0) + (a - 1.0) * cs - sa);
                }
                case biquad_response::high_shelf: {
                    const double a  = std::pow(10.0, spec.gain_db / 40.0);
                    const double sa = 2.0 * std::sqrt(a) * alpha;
                    return normalised(a * ((a + 1.0) + (a - 1.0) * cs + sa), -2.0 * a * ((a - 1.0) + (a + 1.0) * cs),
                                      a * ((a + 1.0) + (a - 1.0) * cs - sa), (a + 1.0) - (a - 1.0) * cs + sa,
                                      2.0 * ((a - 1.0) - (a + 1.0) * cs), (a + 1.0) - (a - 1.0) * cs - sa);
                }
                }
                return unexpected(status::invalid_argument); // a value that names no response
            }

            void butterworth_sections(std::size_t order, double cutoff, span<biquad_row<double>> out) noexcept {
                const double      k     = std::tan(k_pi * cutoff);
                const double      k2    = k * k;
                const std::size_t count = order / 2;
                // The section with the largest alpha (lowest Q, smallest radius) runs first.
                for (std::size_t i = 0; i < count; ++i) {
                    const std::size_t idx = count - 1 - i;
                    const double      alpha =
                        2.0 * std::sin(static_cast<double>(2 * idx + 1) * k_pi / (2.0 * static_cast<double>(order)));
                    const double a0 = 1.0 + alpha * k + k2;
                    out[i] = {k2 / a0, 2.0 * k2 / a0, k2 / a0, 2.0 * (k2 - 1.0) / a0, (1.0 - alpha * k + k2) / a0};
                }
            }

            double cascade_group_delay(span<const biquad_row<double>> sections, double f) noexcept {
                const std::complex<double> zi  = std::polar(1.0, -2.0 * k_pi * f);
                const std::complex<double> zi2 = zi * zi;
                double                     tau = 0.0;
                for (const biquad_row<double>& c : sections) {
                    const std::complex<double> b = c[0] + c[1] * zi + c[2] * zi2;
                    const std::complex<double> a = 1.0 + c[3] * zi + c[4] * zi2;
                    tau +=
                        std::real((c[1] * zi + 2.0 * c[2] * zi2) / b) - std::real((c[3] * zi + 2.0 * c[4] * zi2) / a);
                }
                return tau;
            }

            double cascade_magnitude(span<const biquad_row<double>> sections, double f) noexcept {
                const std::complex<double> zi  = std::polar(1.0, -2.0 * k_pi * f);
                const std::complex<double> zi2 = zi * zi;
                std::complex<double>       r   = 1.0;
                for (const biquad_row<double>& c : sections) {
                    r *= (c[0] + c[1] * zi + c[2] * zi2) / (1.0 + c[3] * zi + c[4] * zi2);
                }
                return std::abs(r);
            }

            stage_latency cookbook_latency(const biquad_row<double>& section, const biquad_spec& spec) noexcept {
                const span<const biquad_row<double>> s(&section, 1);
                const double                         nominal = cascade_group_delay(s, reference_frequency(spec));
                const bool                           all     = passes_everywhere(spec.response);
                double                               peak    = 0.0;
                if (!all) {
                    for (int i = 0; i <= k_grid; ++i) {
                        const double m = cascade_magnitude(s, 0.5 * static_cast<double>(i) / k_grid);
                        peak           = m > peak ? m : peak;
                    }
                }
                const double floor = peak / std::sqrt(2.0);
                double       dev   = 0.0;
                for (int i = 0; i <= k_grid; ++i) {
                    const double f = 0.5 * static_cast<double>(i) / k_grid;
                    if (all || cascade_magnitude(s, f) >= floor) {
                        const double d = std::fabs(cascade_group_delay(s, f) - nominal);
                        dev            = d > dev ? d : dev;
                    }
                }
                return {static_cast<float>(nominal), static_cast<float>(dev)};
            }

            namespace {
                /// The uniform scan's intervals over [0, 1/2], each pole's scan's intervals about its
                /// angle, and the golden-section steps that refine a scan's largest point.
                constexpr std::size_t k_peak_grid   = 256;
                constexpr std::size_t k_pole_points = 64;
                constexpr int         k_golden      = 32;

                /// |H(f)|^2 of one section: |b0 + b1 z^-1 + b2 z^-2|^2 / |1 + a1 z^-1 + a2 z^-2|^2 at
                /// z^-1 = cos - i sin, z^-2 = cos2 - i sin2, as real squares: no complex division.
                double section_power(const biquad_row<double>& c, double cs, double sn, double cs2,
                                     double sn2) noexcept {
                    const double br = c[0] + c[1] * cs + c[2] * cs2;
                    const double bi = c[1] * sn + c[2] * sn2;
                    const double ar = 1.0 + c[3] * cs + c[4] * cs2;
                    const double ai = c[3] * sn + c[4] * sn2;
                    return (br * br + bi * bi) / (ar * ar + ai * ai);
                }

                /// |the cascade of sections 0 to i| at f, for every i at once into m.
                void partial_magnitudes(span<const biquad_row<double>> s, double f, span<double> m) noexcept {
                    const double w  = 2.0 * k_pi * f;
                    const double cs = std::cos(w);
                    const double sn = std::sin(w);
                    const double c2 = cs * cs - sn * sn; // cos 2w
                    const double s2 = 2.0 * sn * cs;     // sin 2w
                    double       p  = 1.0;
                    for (std::size_t i = 0; i < s.size(); ++i) {
                        p *= section_power(s[i], cs, sn, c2, s2);
                        m[i] = std::sqrt(p);
                    }
                }

                /// |the cascade of sections 0 to i| at f.
                double partial_magnitude(span<const biquad_row<double>> s, std::size_t i, double f) noexcept {
                    const double w  = 2.0 * k_pi * f;
                    const double cs = std::cos(w);
                    const double sn = std::sin(w);
                    const double c2 = cs * cs - sn * sn;
                    const double s2 = 2.0 * sn * cs;
                    double       p  = 1.0;
                    for (std::size_t j = 0; j <= i; ++j) {
                        p *= section_power(s[j], cs, sn, c2, s2);
                    }
                    return std::sqrt(p);
                }

                /// The largest |partial i| found by golden section in [lo, hi], its ends included.
                double refine(span<const biquad_row<double>> s, std::size_t i, double lo, double hi) noexcept {
                    constexpr double inv_phi = 0.6180339887498949;
                    double           best    = std::fmax(partial_magnitude(s, i, lo), partial_magnitude(s, i, hi));
                    for (int step = 0; step < k_golden; ++step) {
                        const double m1 = hi - inv_phi * (hi - lo);
                        const double m2 = lo + inv_phi * (hi - lo);
                        if (partial_magnitude(s, i, m1) < partial_magnitude(s, i, m2)) {
                            lo = m1;
                        }
                        else {
                            hi = m2;
                        }
                    }
                    return std::fmax(best, partial_magnitude(s, i, 0.5 * (lo + hi)));
                }

                /// n + 1 points from f0 to f1: each partial's largest, refined about its point, raises
                /// its peak. A largest below 0.98 of the peak found so far is not refined: a pole's scan
                /// samples its resonance within 0.8 % of its top (a step of a quarter of its bandwidth),
                /// so such a scan cannot hold the peak, and the refinements are most of make()'s cost.
                void scan(span<const biquad_row<double>> s, double f0, double f1, std::size_t n,
                          span<double> peaks) noexcept {
                    std::array<double, 8>        m{};
                    std::array<double, 8>        top{};
                    std::array<std::uint16_t, 8> at{}; // n is at most 1,024
                    for (std::size_t g = 0; g <= n; ++g) {
                        partial_magnitudes(s, f0 + (f1 - f0) * static_cast<double>(g) / static_cast<double>(n),
                                           span<double>(m.data(), s.size()));
                        for (std::size_t i = 0; i < s.size(); ++i) {
                            if (m[i] > top[i]) {
                                top[i] = m[i];
                                at[i]  = static_cast<std::uint16_t>(g);
                            }
                        }
                    }
                    const double step = (f1 - f0) / static_cast<double>(n);
                    for (std::size_t i = 0; i < s.size(); ++i) {
                        const double c         = f0 + step * static_cast<double>(at[i]);
                        const double lo        = at[i] > 0 ? c - step : f0;
                        const double hi        = at[i] < n ? c + step : f1;
                        const bool   contender = top[i] >= 0.98 * peaks[i];
                        peaks[i] = std::fmax(peaks[i], contender ? std::fmax(top[i], refine(s, i, lo, hi)) : top[i]);
                    }
                }
            } // namespace

            void cascade_partial_peaks(span<const biquad_row<double>> sections, span<double> peaks) noexcept {
                for (double& p : peaks) {
                    p = 0.0;
                }
                scan(sections, 0.0, 0.5, k_peak_grid, peaks);
                // A resonance can be narrower than the uniform scan's step: each complex pole pair's
                // angle is scanned again over 8 of its bandwidths, 1 - r, either side.
                for (const biquad_row<double>& c : sections) {
                    if (!(c[4] > 0.0)) {
                        continue;
                    }
                    const double r  = std::sqrt(c[4]);
                    const double cs = -c[3] / (2.0 * r);
                    if (!(cs > -1.0 && cs < 1.0)) {
                        continue;
                    }
                    const double fp   = std::acos(cs) / (2.0 * k_pi);
                    const double half = 8.0 * (1.0 - r) / (2.0 * k_pi);
                    const double lo   = std::fmax(0.0, fp - half);
                    const double hi   = std::fmin(0.5, fp + half);
                    if (hi > lo) {
                        scan(sections, lo, hi, k_pole_points, peaks);
                    }
                }
            }

            double linf_scale(span<biquad_row<double>> sections) noexcept {
                std::array<double, 8> peaks{};
                const std::size_t     k = sections.size();
                cascade_partial_peaks(span<const biquad_row<double>>(sections.data(), k),
                                      span<double>(peaks.data(), k));
                double before = 1.0; // the peak of the partial cascade ahead of the section, unscaled
                for (std::size_t i = 0; i + 1 < k; ++i) {
                    const double g = before / peaks[i];
                    for (std::size_t j = 0; j < 3; ++j) {
                        sections[i][j] *= g;
                    }
                    before = peaks[i];
                }
                // The last section carries the rest, so the whole cascade is the design's: the
                // product of the gains telescopes to 1 / (the peak ahead of it).
                for (std::size_t j = 0; j < 3; ++j) {
                    sections[k - 1][j] *= before;
                }
                return peaks[k - 1];
            }

            int to_q2_30(span<const biquad_row<double>> exact, span<biquad_row<std::int32_t>> rows) noexcept {
                constexpr double k_one = 1073741824.0; // 2^30
                const auto       fits  = [](double v, std::int32_t& out) noexcept {
                    constexpr double k_lo = -2147483648.0;                           // -2^31
                    constexpr double k_hi = 2147483648.0;                            // 2^31
                    const double     r    = std::trunc(v < 0.0 ? v - 0.5 : v + 0.5); // half away from zero
                    const bool       ok   = r >= k_lo && r < k_hi;
                    out                   = ok ? static_cast<std::int32_t>(r) : 0;
                    return ok;
                };
                const std::size_t last = exact.size() - 1;
                bool              ok   = true;
                for (std::size_t s = 0; s < exact.size(); ++s) {
                    for (std::size_t j = s == last ? 3 : 0; j < 5; ++j) {
                        ok = fits(exact[s][j] * k_one, rows[s][j]) && ok;
                    }
                }
                if (!ok) {
                    return -1;
                }
                // The last numerator times 2^-k, exact in double, for the least k that fits.
                for (int k = 0; k <= k_max_gain_shift; ++k) {
                    const double scale = std::ldexp(k_one, -k);
                    bool         all   = true;
                    for (std::size_t j = 0; j < 3; ++j) {
                        all = fits(exact[last][j] * scale, rows[last][j]) && all;
                    }
                    if (all) {
                        return k;
                    }
                }
                return -1;
            }

            stage_latency butterworth_latency(span<const biquad_row<double>> sections, double cutoff) noexcept {
                const double nominal = cascade_group_delay(sections, 0.0);
                double       dev     = 0.0;
                for (int i = 0; i <= k_grid; ++i) {
                    const double f = cutoff * static_cast<double>(i) / k_grid;
                    const double d = std::fabs(cascade_group_delay(sections, f) - nominal);
                    dev            = d > dev ? d : dev;
                }
                return {static_cast<float>(nominal), static_cast<float>(dev)};
            }

        } // namespace detail
    } // namespace CATENAE_ABI
} // namespace catenae
