/// @file iir_design.h
/// @brief DspTap's closed-form nonlinear (elliptic) two-path half-band design, carried for the table
/// generator, which writes its sixteen designs into include/catenae/detail/iir_tables.h.
// Copyright 2026 Timothy Place and the catenae contributors
//
// Carried from DspTap's include/tap/dsp/iir_design.h at 4b30a02 (NOTICE.md): Gazsi's closed form
// (Gazsi, "Explicit formulas for lattice wave digital filters", IEEE Trans. CAS 32(1), 1985), with
// DspTap's rewrites that remove its cancellations. Unchanged but for C++17: the functions are inline
// rather than constexpr, over the carried cx_math.h, and run on the host at contraction off.
#ifndef CATENAE_TOOLS_TABLEGEN_IIR_DESIGN_H
#define CATENAE_TOOLS_TABLEGEN_IIR_DESIGN_H

#include <array>
#include <cstddef>

#include "cx_math.h"

namespace catenae_tablegen {

    /// Every design here meets -(A + this) dB on its stopband.
    inline constexpr double k_iir_design_margin_db = 1.0;

    /// The most allpass coefficients a nonlinear half-band design holds:
    /// orders up to 33.
    inline constexpr std::size_t k_max_halfband_coefficients = 16;

    // ------------------------------------------------------------------------
    // The nonlinear (elliptic) two-path half-band
    // ------------------------------------------------------------------------

    /// The selectivity k = tan^2(pi f_pass) and the nome q of the elliptic
    /// half-band whose passband ends at f_pass of its higher rate (Gazsi
    /// 1985: k' = sqrt(1 - k^2), q0 = (1 - k'^(1/2)) / (2 (1 + k'^(1/2))), q =
    /// q0 + 2 q0^5 + 15 q0^9 + 150 q0^13), with 1 - k'^(1/2) computed as
    /// k^2 / ((1 + k'^(1/2)) (1 + k')), which has no cancellation.
    struct halfband_modulus {
        double selectivity = 0.0; ///< k
        double nome        = 0.0; ///< q
        double root        = 0.0; ///< k^(1/2) = tan(pi f_pass), unrounded by the square
    };

    /// @pre 0 < f_pass < 1/4.
    inline halfband_modulus halfband_nome(double f_pass) noexcept {
        const double t  = cx::tan_pi(f_pass);
        const double k  = t * t;
        const double kp = cx::sqrt((1.0 - k) * (1.0 + k)); // k'
        const double kk = cx::sqrt(kp);                    // k'^(1/2)
        const double e  = 0.5 * (k * k / ((1.0 + kk) * (1.0 + kp))) / (1.0 + kk);
        const double e4 = e * e * e * e;
        return {k, e * (1.0 + e4 * (2.0 + e4 * (15.0 + 150.0 * e4))), t};
    }

    /// The closed-form stopband attenuation, in dB, of the order-N elliptic
    /// half-band with passband edge f_pass: 10 log10(1 + q^(-N/2) / 4)
    /// (the degree equation q1 = q^N with the bireciprocal ripple tie).
    inline double halfband_attenuation_db(int order, double f_pass) noexcept {
        const double lq = -cx::log(halfband_nome(f_pass).nome);
        const double t  = cx::exp(0.5 * static_cast<double>(order) * lq - 2.0 * cx::k_ln2);
        return 10.0 * cx::log1p(t) / cx::k_ln10;
    }

    /// The smallest odd order N >= 3 whose attenuation reaches stop_db at
    /// passband edge f_pass of the higher rate; 0 when it exceeds 2
    /// k_max_halfband_coefficients + 1.
    inline int halfband_order(double stop_db, double f_pass) noexcept {
        const double lq   = -cx::log(halfband_nome(f_pass).nome);
        const double need = 2.0 * (2.0 * cx::k_ln2 + cx::log(cx::exp10m1(stop_db / 10.0))) / lq;
        int          n    = 3;
        while (static_cast<double>(n) < need) {
            n += 2;
        }
        return n <= 2 * static_cast<int>(k_max_halfband_coefficients) + 1 ? n : 0;
    }

    /// A nonlinear two-path half-band: (order - 1) / 2 allpass coefficients,
    /// ascending; even indices are path 0's sections, odd indices path 1's.
    struct nonlinear_halfband_design {
        std::array<double, k_max_halfband_coefficients> coefficients{};
        std::size_t                                     count       = 0; ///< (order - 1) / 2
        int                                             order       = 0; ///< N, odd; 0: no design
        double                                          f_pass      = 0; ///< passband edge over the higher rate
        double                                          stopband_db = 0; ///< closed-form attenuation, dB

        /// Sections in path p (0 or 1).
        inline std::size_t path_size(std::size_t p) const noexcept { return (count + 1 - p) / 2; }
        /// Path p's i-th section coefficient.
        inline double path_coefficient(std::size_t p, std::size_t i) const noexcept { return coefficients[2 * i + p]; }
    };

    /// The order-N elliptic half-band with passband edge f_pass of its higher
    /// rate. @pre order odd, 3 <= order <= 2 k_max_halfband_coefficients + 1,
    /// 0 < f_pass < 1/4.
    inline nonlinear_halfband_design design_nonlinear_halfband_order(int order, double f_pass) noexcept {
        nonlinear_halfband_design out{};
        if (order < 3 || order % 2 == 0 || order > 2 * static_cast<int>(k_max_halfband_coefficients) + 1) {
            return out;
        }
        const halfband_modulus m  = halfband_nome(f_pass);
        const double           k  = m.selectivity;
        const double           t  = m.root;
        const double           q  = m.nome;
        const double           q2 = q * q;
        const double           q4 = cx::sqrt(cx::sqrt(q)); // q^(1/4)
        const double           n  = static_cast<double>(order);
        out.order                 = order;
        out.count                 = static_cast<std::size_t>((order - 1) / 2);
        out.f_pass                = f_pass;
        out.stopband_db           = halfband_attenuation_db(order, f_pass);
        for (std::size_t c = 1; c <= out.count; ++c) {
            const double cd = static_cast<double>(c);
            // The critical frequency Omega_c by its theta-function series
            // (Gazsi 1985): 2 q^(1/4) sum_m (-1)^m q^(m(m+1)) sin((2m+1) c pi / n)
            // over 1 + 2 sum_{m>=1} (-1)^m q^(m^2) cos(2 m c pi / n). The
            // powers step by q^(2m) and q^(2m-1); a term below 2^-60 of the
            // leading one ends the sum.
            double num     = cx::sin_pi(cd / n);
            double den     = 1.0;
            double p_num   = 1.0; // q^(m(m+1))
            double p_den   = 1.0; // q^(m^2)
            double inc_num = 1.0; // q^(2m)
            double inc_den = q;   // q^(2m - 1)
            double sign    = 1.0;
            for (int i = 1; i < 12; ++i) {
                const double id = static_cast<double>(i);
                inc_num *= q2;
                p_num *= inc_num;
                p_den *= inc_den;
                inc_den *= q2;
                sign = -sign;
                if (p_den < 8.673617379884035e-19) { // 2^-60, and p_num < p_den
                    break;
                }
                num += sign * p_num * cx::sin_pi((2.0 * id + 1.0) * cd / n);
                den += 2.0 * sign * p_den * cx::cos_pi(2.0 * id * cd / n);
            }
            const double w  = 2.0 * q4 * num / den;
            const double w2 = w * w;
            // a = (1 - x) / (1 + x), x = sqrt((1 - w^2 k)(1 - w^2 / k)) / (1 + w^2)
            // (Gazsi 1985, the bireciprocal case), as (1 - x^2) / (1 + x)^2,
            // with 1 - w^2 / k = (t - w)(t + w) / k (t = k^(1/2) = tan(pi
            // f_pass)): near the band edge w approaches t, and the difference
            // of two doubles is exact there, where 1 - w^2 / k would carry the
            // roundings of both squares, amplified.
            const double x            = cx::sqrt((1.0 - w2 * k) * ((t - w) * (t + w) / k)) / (1.0 + w2);
            const double one_minus_x2 = w2 * ((1.0 + k) * (1.0 + k)) / (k * ((1.0 + w2) * (1.0 + w2)));
            out.coefficients[c - 1]   = one_minus_x2 / ((1.0 + x) * (1.0 + x));
        }
        // Ascending (they come out so; the insertion sort makes it the contract).
        for (std::size_t i = 1; i < out.count; ++i) {
            for (std::size_t j = i; j > 0 && out.coefficients[j] < out.coefficients[j - 1]; --j) {
                const double swap       = out.coefficients[j];
                out.coefficients[j]     = out.coefficients[j - 1];
                out.coefficients[j - 1] = swap;
            }
        }
        return out;
    }

    /// The design at a spec point: stopband A (stop_db), passband edge p of
    /// the chain's lowest rate, design divisor d; the smallest order meeting
    /// A + margin_db. order == 0 when no order up to 33 does or the spec is
    /// out of range (0 < p / d < 1/2).
    inline nonlinear_halfband_design design_nonlinear_halfband(double stop_db, double passband, int divisor = 1,
                                                               double margin_db = k_iir_design_margin_db) noexcept {
        if (!(divisor >= 1) || !(passband > 0.0) || !(passband / static_cast<double>(divisor) < 0.5)) {
            return {};
        }
        const double f_pass = passband / (2.0 * static_cast<double>(divisor));
        const int    order  = halfband_order(stop_db + margin_db, f_pass);
        if (order == 0) {
            return {};
        }
        return design_nonlinear_halfband_order(order, f_pass);
    }

} // namespace catenae_tablegen

#endif // CATENAE_TOOLS_TABLEGEN_IIR_DESIGN_H
