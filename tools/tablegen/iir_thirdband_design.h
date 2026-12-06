/// @file iir_thirdband_design.h
/// @brief The designer of the nonlinear three-path third-band, for the table generator, which
/// writes its sixteen designs into include/catenae/iir_tables.h.
//
// Copyright 2026 Timothy Place
//
// catenae's own (D57). The structure is Renfors and Saramaki's N-path recursive filter (Renfors and
// Saramaki, "Recursive Nth-band digital filters, part I: design and properties", IEEE Trans. CAS
// 34(1), 1987) at N = 3,
//   H(z) = 1/3 [A0(z^3) + z^-1 A1(z^3) + z^-2 A2(z^3)],
// each path a cascade of first-order allpass sections (a + w^-1) / (1 + a w^-1) in w = z^3. The
// half-band has a closed form (iir_design.h); by 3 there is none in the literature, so the
// coefficients are found numerically: Lawson's reweighted least squares (Lawson, "Contributions to
// the theory of linear least maximum approximation", UCLA, 1961) on the complex response over the
// stopband 1/3 +- f_pass, each least squares by Levenberg's (1944) and Marquardt's (1963) damped
// Gauss-Newton with an analytic Jacobian. The passband needs no term: with allpass paths the power
// of H at f, at f + 1/3 and at f - 1/3 sums to one, so a small stopband is a flat passband.
//
// Every count is fixed and nothing is seeded, and every operation is IEEE double arithmetic over
// cx_math.h, round to nearest, so at contraction off the designs are to be the same bits on every
// host. They are compared on two: x86-64 Linux, where the header was written, and AArch64 Linux
// (tools/tablegen/check_iir.cmake; CAT-IIR-TABLES-002 pins the table's). A change to a count, to
// the start or to the order of an operation here moves those bits, and so moves the pins.

#ifndef CATENAE_TOOLS_TABLEGEN_IIR_THIRDBAND_DESIGN_H
#define CATENAE_TOOLS_TABLEGEN_IIR_THIRDBAND_DESIGN_H

#include <array>
#include <cstddef>
#include <vector>

#include "cx_math.h"
#include "iir_design.h"

namespace catenae_tablegen {

    /// The paths of a third-band.
    inline constexpr std::size_t k_thirdband_paths = 3;

    /// The most allpass coefficients a nonlinear third-band design holds.
    inline constexpr std::size_t k_max_thirdband_coefficients = 16;

    /// The fewest the search tries: a section in each of the first two paths.
    inline constexpr std::size_t k_min_thirdband_coefficients = 2;

    /// The design's points, crowded toward both edges of the stopband.
    inline constexpr std::size_t k_thirdband_design_points = 600;

    /// The points the attained attenuation is measured on, uniform over the stopband.
    inline constexpr std::size_t k_thirdband_measuring_points = 400001;

    /// Lawson's reweightings, and the damped Gauss-Newton steps of each.
    inline constexpr int k_thirdband_reweightings = 120;
    inline constexpr int k_thirdband_steps        = 24;

    /// The dampings tried before a step is given up.
    inline constexpr int k_thirdband_attempts = 12;

    /// A coefficient's bounds: strictly inside (0, 1).
    inline constexpr double k_thirdband_low  = 1.0e-6;
    inline constexpr double k_thirdband_high = 1.0 - 1.0e-6;

    /// A nonlinear three-path third-band: its coefficients path after path.
    struct nonlinear_thirdband_design {
        std::array<double, k_max_thirdband_coefficients> coefficients{};
        std::size_t                                      count       = 0; ///< 0: no design
        double                                           f_pass      = 0; ///< passband edge over the higher rate
        double                                           stopband_db = 0; ///< attained on the measuring points

        /// Sections in path p (0, 1 or 2) when the coefficients are dealt in turn.
        inline std::size_t path_size(std::size_t p) const noexcept {
            return (count + 2 - p) / 3;
        }

        /// Where path p's sections start.
        inline std::size_t path_offset(std::size_t p) const noexcept {
            return p == 0 ? 0 : (p == 1 ? path_size(0) : path_size(0) + path_size(1));
        }

        /// Path p's i-th section coefficient.
        inline double path_coefficient(std::size_t p, std::size_t i) const noexcept {
            return coefficients[path_offset(p) + i];
        }
    };

    namespace thirdband_detail {

        struct cplx {
            double re;
            double im;
        };

        inline cplx mul(cplx a, cplx b) noexcept {
            return {a.re * b.re - a.im * b.im, a.re * b.im + a.im * b.re};
        }

        inline cplx div(cplx a, cplx b) noexcept {
            const double d = b.re * b.re + b.im * b.im;
            return {(a.re * b.re + a.im * b.im) / d, (a.im * b.re - a.re * b.im) / d};
        }

        /// What the response needs of a frequency f, cycles per sample of the higher rate: w^-1 =
        /// e^(-j 2 pi 3 f) and each path's z^-k. The circular functions are the cost of a
        /// response, and a frequency's do not change while its design is made, so they are
        /// computed once.
        struct point {
            cplx                                w;
            std::array<cplx, k_thirdband_paths> z;
        };

        inline point point_at(double f) noexcept {
            point p{};
            p.w = {cx::cos_pi(6.0 * f), -cx::sin_pi(6.0 * f)};
            for (std::size_t k = 0; k < k_thirdband_paths; ++k) {
                const double kd = static_cast<double>(k);
                p.z[k]          = {cx::cos_pi(2.0 * kd * f), -cx::sin_pi(2.0 * kd * f)};
            }
            return p;
        }

        using coefficients = std::array<double, k_max_thirdband_coefficients>;

        /// H at a point, and its derivative by each coefficient when dh is not null: a section's
        /// derivative by its coefficient is the section times (1 - w^-2) / ((a + w^-1)(1 + a w^-1)).
        inline cplx response(const nonlinear_thirdband_design& d, const point& at, cplx* dh) noexcept {
            const cplx one_minus_w2{1.0 - (at.w.re * at.w.re - at.w.im * at.w.im), -2.0 * at.w.re * at.w.im};
            cplx       h{0.0, 0.0};
            for (std::size_t k = 0; k < k_thirdband_paths; ++k) {
                const std::size_t                              sections = d.path_size(k);
                const std::size_t                              offset   = d.path_offset(k);
                cplx                                           p        = at.z[k];
                std::array<cplx, k_max_thirdband_coefficients> g{};
                for (std::size_t i = 0; i < sections; ++i) {
                    const double c   = d.coefficients[offset + i];
                    const cplx   num = {c + at.w.re, at.w.im};
                    const cplx   den = {1.0 + c * at.w.re, c * at.w.im};
                    p                = mul(p, div(num, den));
                    if (dh != nullptr) {
                        g[i] = div(one_minus_w2, mul(num, den));
                    }
                }
                h.re += p.re / 3.0;
                h.im += p.im / 3.0;
                if (dh != nullptr) {
                    for (std::size_t i = 0; i < sections; ++i) {
                        const cplx t   = mul(p, g[i]);
                        dh[offset + i] = {t.re / 3.0, t.im / 3.0};
                    }
                }
            }
            return h;
        }

        using matrix = std::array<coefficients, k_max_thirdband_coefficients>;

        /// Solves the symmetric positive definite m x = b in place by Cholesky's factors, x in b;
        /// false when m is not positive definite.
        inline bool solve(matrix& m, coefficients& b, std::size_t n) noexcept {
            for (std::size_t j = 0; j < n; ++j) {
                double d = m[j][j];
                for (std::size_t k = 0; k < j; ++k) {
                    d -= m[j][k] * m[j][k];
                }
                if (!(d > 0.0)) {
                    return false;
                }
                m[j][j] = cx::sqrt(d);
                for (std::size_t i = j + 1; i < n; ++i) {
                    double s = m[i][j];
                    for (std::size_t k = 0; k < j; ++k) {
                        s -= m[i][k] * m[j][k];
                    }
                    m[i][j] = s / m[j][j];
                }
            }
            for (std::size_t i = 0; i < n; ++i) {
                double s = b[i];
                for (std::size_t k = 0; k < i; ++k) {
                    s -= m[i][k] * b[k];
                }
                b[i] = s / m[i][i];
            }
            for (std::size_t i = n; i-- > 0;) {
                double s = b[i];
                for (std::size_t k = i + 1; k < n; ++k) {
                    s -= m[k][i] * b[k];
                }
                b[i] = s / m[i][i];
            }
            return true;
        }

        /// The design's points and their weights.
        struct grid {
            std::array<point, k_thirdband_design_points>  at;
            std::array<double, k_thirdband_design_points> weight;
        };

        /// The weighted sum of squares of H over the grid.
        inline double cost(const nonlinear_thirdband_design& d, const grid& g) noexcept {
            double sum = 0.0;
            for (std::size_t j = 0; j < k_thirdband_design_points; ++j) {
                const cplx h = response(d, g.at[j], nullptr);
                sum += g.weight[j] * g.weight[j] * (h.re * h.re + h.im * h.im);
            }
            return sum;
        }

        /// A coefficient held inside its bounds.
        inline double bounded(double v) noexcept {
            return v < k_thirdband_low ? k_thirdband_low : (v > k_thirdband_high ? k_thirdband_high : v);
        }

        /// The normal equations of the weighted least squares at d: the lower triangle of J^T J
        /// and J^T r, the residual r being H itself.
        inline void normal_equations(const nonlinear_thirdband_design& d, const grid& g, matrix& jtj,
                                     coefficients& jtr) noexcept {
            std::array<cplx, k_max_thirdband_coefficients> dh{};
            for (std::size_t j = 0; j < k_thirdband_design_points; ++j) {
                const cplx   h  = response(d, g.at[j], dh.data());
                const double w2 = g.weight[j] * g.weight[j];
                for (std::size_t r = 0; r < d.count; ++r) {
                    jtr[r] += w2 * (dh[r].re * h.re + dh[r].im * h.im);
                    for (std::size_t c = 0; c <= r; ++c) {
                        jtj[r][c] += w2 * (dh[r].re * dh[c].re + dh[r].im * dh[c].im);
                    }
                }
            }
        }

        /// Where a step damped by lambda leads from d: the solution of J^T J, its diagonal times
        /// 1 + lambda, against -J^T r, added and bounded. False when that matrix is not positive
        /// definite, and trial is then as it was.
        inline bool damped_step(const nonlinear_thirdband_design& d, const matrix& jtj, const coefficients& jtr,
                                double lambda, nonlinear_thirdband_design& trial) noexcept {
            matrix       m = jtj;
            coefficients b{};
            for (std::size_t r = 0; r < d.count; ++r) {
                m[r][r] = jtj[r][r] * (1.0 + lambda);
                b[r]    = -jtr[r];
            }
            if (!solve(m, b, d.count)) {
                return false;
            }
            for (std::size_t r = 0; r < d.count; ++r) {
                trial.coefficients[r] = bounded(d.coefficients[r] + b[r]);
            }
            return true;
        }

        /// k_thirdband_steps damped Gauss-Newton steps on the weighted least squares, in place:
        /// a step that lowers the cost is taken and the damping divided by 3; one that does not
        /// multiplies it by 4 and is tried again, and the steps end when no damping lowers it.
        inline void least_squares(nonlinear_thirdband_design& d, const grid& g) noexcept {
            double lambda  = 1.0e-3;
            double current = cost(d, g);
            for (int step = 0; step < k_thirdband_steps; ++step) {
                matrix       jtj{};
                coefficients jtr{};
                normal_equations(d, g, jtj, jtr);
                bool moved = false;
                for (int attempt = 0; attempt < k_thirdband_attempts && !moved; ++attempt) {
                    nonlinear_thirdband_design trial = d;
                    if (damped_step(d, jtj, jtr, lambda, trial)) {
                        const double next = cost(trial, g);
                        if (next < current) {
                            d       = trial;
                            current = next;
                            moved   = true;
                        }
                    }
                    lambda = moved ? lambda / 3.0 : lambda * 4.0;
                }
                if (!moved) {
                    return;
                }
            }
        }

    } // namespace thirdband_detail

    /// A stopband's points, made once for every count the search tries at its edge.
    struct thirdband_stopband {
        double                               f_pass = 0;
        thirdband_detail::grid               design{};
        std::vector<thirdband_detail::point> measuring{};
    };

    /// The points of the stopband 1/3 +- f_pass: the design's at lo + (hi - lo) (1 - cos(pi j /
    /// (points - 1))) / 2, the measuring ones uniform, both ends included.
    /// @pre 0 < f_pass < 1/6.
    inline thirdband_stopband thirdband_stopband_at(double f_pass) {
        thirdband_stopband s{};
        const double       lo = 1.0 / 3.0 - f_pass;
        const double       hi = 1.0 / 3.0 + f_pass;
        s.f_pass              = f_pass;
        for (std::size_t j = 0; j < k_thirdband_design_points; ++j) {
            const double u =
                0.5 * (1.0 - cx::cos_pi(static_cast<double>(j) / static_cast<double>(k_thirdband_design_points - 1)));
            s.design.at[j] = thirdband_detail::point_at(lo + (hi - lo) * u);
        }
        s.measuring.reserve(k_thirdband_measuring_points);
        for (std::size_t j = 0; j < k_thirdband_measuring_points; ++j) {
            s.measuring.push_back(thirdband_detail::point_at(
                lo + (hi - lo) * static_cast<double>(j) / static_cast<double>(k_thirdband_measuring_points - 1)));
        }
        return s;
    }

    /// The largest |H| on the stopband's measuring points, in dB.
    inline double thirdband_attenuation_db(const nonlinear_thirdband_design& d, const thirdband_stopband& s) noexcept {
        double peak = 0.0;
        for (const thirdband_detail::point& at : s.measuring) {
            const thirdband_detail::cplx h = thirdband_detail::response(d, at, nullptr);
            const double                 m = h.re * h.re + h.im * h.im;
            peak                           = m > peak ? m : peak;
        }
        return 20.0 * cx::log(cx::sqrt(peak)) / cx::k_ln10;
    }

    /// The third-band of count coefficients on a stopband. The start is ascending, a_i = sin^2(pi
    /// t / 2) (1 - 0.3 (1 - t)) at t = (i + 1) / (count + 1), dealt to the paths in turn; each
    /// reweighting multiplies a point's weight by its magnitude over the peak plus 1e-3 and
    /// divides by the largest; the reweighting whose peak on the design's points is least is kept.
    /// @pre k_min_thirdband_coefficients <= count <= k_max_thirdband_coefficients.
    inline nonlinear_thirdband_design design_nonlinear_thirdband_count(std::size_t               count,
                                                                       const thirdband_stopband& s) noexcept {
        namespace td = thirdband_detail;
        nonlinear_thirdband_design d{};
        if (count < k_min_thirdband_coefficients || count > k_max_thirdband_coefficients) {
            return {};
        }
        d.count  = count;
        d.f_pass = s.f_pass;
        for (std::size_t i = 0; i < count; ++i) {
            const double t = static_cast<double>(i + 1) / static_cast<double>(count + 1);
            const double q = cx::sin_pi(0.5 * t);
            d.coefficients[d.path_offset(i % k_thirdband_paths) + i / k_thirdband_paths] =
                q * q * (1.0 - 0.3 * (1.0 - t));
        }
        td::grid g = s.design;
        for (double& w : g.weight) {
            w = 1.0;
        }
        double                     best = 2.0;
        nonlinear_thirdband_design kept = d;
        for (int pass = 0; pass < k_thirdband_reweightings; ++pass) {
            td::least_squares(d, g);
            std::array<double, k_thirdband_design_points> magnitude{};
            double                                        peak = 0.0;
            for (std::size_t j = 0; j < k_thirdband_design_points; ++j) {
                const td::cplx h = td::response(d, g.at[j], nullptr);
                magnitude[j]     = cx::sqrt(h.re * h.re + h.im * h.im);
                peak             = magnitude[j] > peak ? magnitude[j] : peak;
            }
            if (peak < best) {
                best = peak;
                kept = d;
            }
            double top = 0.0;
            for (std::size_t j = 0; j < k_thirdband_design_points; ++j) {
                g.weight[j] = g.weight[j] * (magnitude[j] / peak + 1.0e-3);
                top         = g.weight[j] > top ? g.weight[j] : top;
            }
            for (std::size_t j = 0; j < k_thirdband_design_points; ++j) {
                g.weight[j] = g.weight[j] / top;
            }
        }
        kept.stopband_db = thirdband_attenuation_db(kept, s);
        return kept;
    }

    /// The nonlinear third-band for a stopband target (dB, positive) and a passband edge pass (a
    /// fraction of the lower rate's Nyquist band, divided by the design divisor): the fewest
    /// coefficients, from k_min_thirdband_coefficients, whose attained attenuation holds the
    /// target with the half-band's margin. A count of 0 when none up to
    /// k_max_thirdband_coefficients does.
    inline nonlinear_thirdband_design design_nonlinear_thirdband(double stop_db, double pass, int divisor) {
        const thirdband_stopband s = thirdband_stopband_at(pass / static_cast<double>(divisor) / 3.0);
        for (std::size_t n = k_min_thirdband_coefficients; n <= k_max_thirdband_coefficients; ++n) {
            const nonlinear_thirdband_design d = design_nonlinear_thirdband_count(n, s);
            if (d.stopband_db <= -(stop_db + k_iir_design_margin_db)) {
                return d;
            }
        }
        return {};
    }

} // namespace catenae_tablegen

#endif // CATENAE_TOOLS_TABLEGEN_IIR_THIRDBAND_DESIGN_H
