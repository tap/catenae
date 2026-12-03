/// @file iir_design.h
/// @brief DspTap's closed-form nonlinear (elliptic) two-path half-band design, carried for the table
/// generator, which writes its sixteen designs into include/catenae/detail/iir_tables.h.
//
// Copyright 2026 Timothy Place
//
// Carried from DspTap's include/tap/dsp/iir_design.h at 4b30a02 (NOTICE.md): Gazsi's closed form
// (Gazsi, "Explicit formulas for lattice wave digital filters", IEEE Trans. CAS 32(1), 1985), with
// DspTap's rewrites that remove its cancellations; and the guard band filter's odd-order Chebyshev II
// (the bilinear transform of the analogue prototype, every section at unity DC gain, then the L-inf
// gains, Jackson 1970). Unchanged but for C++17: the functions are inline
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
        inline std::size_t path_size(std::size_t p) const noexcept {
            return (count + 1 - p) / 2;
        }

        /// Path p's i-th section coefficient.
        inline double path_coefficient(std::size_t p, std::size_t i) const noexcept {
            return coefficients[2 * i + p];
        }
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

    /// The most sections a Chebyshev II design holds: orders up to 15 (DspTap's iir_tables.h).
    inline constexpr std::size_t k_max_cheby2_sections = 8;

    /// One second-order section (b0 + b1 z^-1 + b2 z^-2) / (1 + a1 z^-1 + a2
    /// z^-2); a first-order section has b2 == a2 == 0.
    struct iir_section {
        double b0 = 0.0;
        double b1 = 0.0;
        double b2 = 0.0;
        double a1 = 0.0;
        double a2 = 0.0;
    };

    /// An odd-order Chebyshev II low-pass as sections ordered by increasing
    /// pole radius (the first-order section among them, where its radius
    /// falls).
    struct cheby2_design {
        std::array<iir_section, k_max_cheby2_sections> sections{};
        std::array<double, k_max_cheby2_sections>      pole_radius{};
        std::size_t                                    count     = 0; ///< (order + 1) / 2
        int                                            order     = 0; ///< odd; 0: no design
        double                                         stop_edge = 0; ///< where it reaches A, a fraction of its rate
    };

    namespace detail {

        struct cplx {
            double re = 0.0;
            double im = 0.0;
        };

        inline cplx operator+(cplx a, cplx b) noexcept {
            return {a.re + b.re, a.im + b.im};
        }

        inline cplx operator-(cplx a, cplx b) noexcept {
            return {a.re - b.re, a.im - b.im};
        }

        inline cplx operator/(cplx a, cplx b) noexcept {
            const double d = b.re * b.re + b.im * b.im;
            return {(a.re * b.re + a.im * b.im) / d, (a.im * b.re - a.re * b.im) / d};
        }

        inline double norm(cplx a) noexcept {
            return a.re * a.re + a.im * a.im;
        }

    } // namespace detail

    /// The order-n Chebyshev II low-pass flat within ripple_db to passband p
    /// (a fraction of its rate) and stop_db down from its stopband edge, every
    /// section at unity DC gain (the L-inf gains apply on top:
    /// apply_section_gains). @pre order odd, 3 <= order <= 2
    /// k_max_cheby2_sections - 1, 0 < p < 1/2, stop_db > ripple_db > 0.
    inline cheby2_design design_cheby2_lowpass(int order, double passband, double stop_db,
                                               double ripple_db = 0.01) noexcept {
        cheby2_design out{};
        if (order < 3 || order % 2 == 0 || order > 2 * static_cast<int>(k_max_cheby2_sections) - 1
            || !(passband > 0.0 && passband < 0.5) || !(stop_db > ripple_db && ripple_db > 0.0)) {
            return out;
        }
        const double      n    = static_cast<double>(order);
        const std::size_t m    = static_cast<std::size_t>((order - 1) / 2);
        const double      a10  = cx::exp10m1(stop_db / 10.0);   // 10^(A/10) - 1 = 1 / eps^2
        const double      r10  = cx::exp10m1(ripple_db / 10.0); // 10^(rp/10) - 1
        const double      op   = cx::tan_pi(passband);          // prewarped passband edge
        const double      dd   = cx::sqrt(a10 / r10);
        const double      os   = op * cx::cosh(cx::acosh(dd) / n); // stopband edge
        const double      mu   = cx::asinh(cx::sqrt(a10)) / n;     // asinh(1 / eps) / n
        const double      sh   = cx::sinh(mu);
        const double      ch   = cx::cosh(mu);
        out.order              = order;
        out.count              = m + 1;
        out.stop_edge          = cx::atan_pi(os);
        const detail::cplx one = {1.0, 0.0};
        for (std::size_t k = 1; k <= m; ++k) {
            const double       th = static_cast<double>(2 * k - 1) / (2.0 * n); // theta_k / pi
            const double       st = cx::sin_pi(th);
            const double       ct = cx::cos_pi(th);
            const detail::cplx cheb{-sh * st, ch * ct};                 // Chebyshev I pole
            const detail::cplx pz  = detail::cplx{os, 0.0} / cheb;      // the analogue pole
            const detail::cplx zp  = (one + pz) / (one - pz);           // bilinear
            const double       oz  = os / ct;                           // the analogue zero j oz
            const double       cz  = (1.0 - oz * oz) / (1.0 + oz * oz); // Re of its image on |z| = 1
            iir_section&       s   = out.sections[k - 1];
            const double       g   = detail::norm(one - zp) / (2.0 * (1.0 - cz)); // unity DC
            s.b0                   = g;
            s.b1                   = -2.0 * cz * g;
            s.b2                   = g;
            s.a1                   = -2.0 * zp.re;
            s.a2                   = detail::norm(zp);
            out.pole_radius[k - 1] = cx::sqrt(s.a2);
        }
        {
            const double pr    = -os / sh; // the real pole, theta = pi / 2
            const double zr    = (1.0 + pr) / (1.0 - pr);
            iir_section& s     = out.sections[m];
            const double g     = 0.5 * (1.0 - zr);
            s.b0               = g;
            s.b1               = g;
            s.b2               = 0.0;
            s.a1               = -zr;
            s.a2               = 0.0;
            out.pole_radius[m] = cx::abs(zr);
        }
        for (std::size_t i = 1; i < out.count; ++i) {
            for (std::size_t j = i; j > 0 && out.pole_radius[j] < out.pole_radius[j - 1]; --j) {
                const iir_section ts   = out.sections[j];
                out.sections[j]        = out.sections[j - 1];
                out.sections[j - 1]    = ts;
                const double tr        = out.pole_radius[j];
                out.pole_radius[j]     = out.pole_radius[j - 1];
                out.pole_radius[j - 1] = tr;
            }
        }
        return out;
    }

    /// Scales section i's numerator by gains[i] for i < count - 1 and the
    /// last section's by 1 / prod(gains): the L-inf distribution (Jackson
    /// 1970) when gains are each partial cascade's 1 / peak; the DC gain of
    /// the whole cascade is unchanged.
    inline cheby2_design apply_section_gains(cheby2_design d, const double* gains, std::size_t gain_count) noexcept {
        if (d.count == 0) {
            return d;
        }
        double carried = 1.0;
        for (std::size_t i = 0; i + 1 < d.count && i < gain_count; ++i) {
            d.sections[i].b0 *= gains[i];
            d.sections[i].b1 *= gains[i];
            d.sections[i].b2 *= gains[i];
            carried *= gains[i];
        }
        iir_section& last = d.sections[d.count - 1];
        last.b0 /= carried;
        last.b1 /= carried;
        last.b2 /= carried;
        return d;
    }

} // namespace catenae_tablegen

#endif // CATENAE_TOOLS_TABLEGEN_IIR_DESIGN_H
