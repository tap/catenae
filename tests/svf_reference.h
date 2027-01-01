/// @file svf_reference.h
/// @brief What svf's battery holds the filter against: its rows, its transfer function, its
/// group delay and its kernel, each written again here in double from the literature, and a
/// count of a design's decay over the transition its stored words give.
//
// Copyright 2026 Timothy Place
//
// Nothing here is the library's: a row is made by the table of the design's card, the transfer
// function is the prototype's (s^2 + k s + 1 under n2 s^2 + n1 s + n0), a frame is Simper's
// second listing, and the damping is formed with a fused multiply-add's exact product, which
// the library's own does without.

#ifndef CATENAE_TESTS_SVF_REFERENCE_H
#define CATENAE_TESTS_SVF_REFERENCE_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/detail/residue.h"
#include "catenae/span.h"
#include "catenae/svf.h"
#include "catenae/svf_design.h"

namespace svf_reference {

    constexpr double pi         = 3.14159265358979323846;
    constexpr double butter     = 0.70710678118654752;
    constexpr double infinity   = std::numeric_limits<double>::infinity();
    constexpr double half_power = 0.5 * (1.0 - 1.0 / 64.0); // the band's threshold, of the largest power gain

    using catenae::svf_response;

    /// Whether two values are the same value: an exact comparison, and meant.
    template <typename T>
    constexpr bool is(T a, T b) {
        return !(a < b) && !(a > b);
    }

    /// The Butterworth Qs of orders 4, 6 and 8, sharpest last (Oppenheim and Schafer).
    constexpr std::array<double, 2> q_of_two   = {0.54119610014619698, 1.30656296487637653};
    constexpr std::array<double, 3> q_of_three = {0.51763809020504152, 0.70710678118654752, 1.93185165257813657};
    constexpr std::array<double, 4> q_of_four  = {0.50979557910415917, 0.60134488693504529, 0.89997622313641570,
                                                  2.56291544774150618};

    constexpr std::array<svf_response, 10> every_response = {
        svf_response::lowpass,    svf_response::highpass, svf_response::bandpass, svf_response::notch,
        svf_response::allpass,    svf_response::peak,     svf_response::bell,     svf_response::low_shelf,
        svf_response::high_shelf, svf_response::morph};

    inline const char* name_of(svf_response r) {
        constexpr std::array<const char*, 10> names = {"lowpass", "highpass", "bandpass",  "notch",      "allpass",
                                                       "peak",    "bell",     "low_shelf", "high_shelf", "morph"};
        return names[static_cast<std::size_t>(r)];
    }

    inline bool reads_gain(svf_response r) {
        return r == svf_response::bell || r == svf_response::low_shelf || r == svf_response::high_shelf;
    }

    /// A spec in S from doubles.
    template <typename S>
    catenae::svf_spec<S> spec(svf_response r, double f, double q = butter, double gain_db = 0.0, double position = 0.0,
                              double resonance = 0.0, std::uint32_t ramp = 0) {
        using real = typename catenae::svf_spec<S>::real;
        return {r,
                static_cast<real>(f),
                static_cast<real>(q),
                static_cast<real>(resonance),
                static_cast<real>(position),
                static_cast<real>(gain_db),
                ramp};
    }

    /// The design a spec makes, which the test expects to be made.
    template <typename S, std::size_t Sections = 1>
    catenae::svf_design<S, Sections> made(const catenae::svf_spec<S>& s) {
        const auto d = catenae::svf_design<S, Sections>::from_spec(s);
        EXPECT_TRUE(d.has_value()) << name_of(s.response) << " at " << static_cast<double>(s.frequency) << ", Q "
                                   << static_cast<double>(s.q) << ", " << Sections << " sections";
        if (!d.has_value()) {
            // A design refused is the one failed expectation above; the test goes on with a
            // design that is made anywhere.
            return *catenae::svf_design<S, Sections>::from_spec(spec<S>(svf_response::lowpass, 0.1));
        }
        return *d;
    }

    /// A section's row, in double.
    struct row {
        double g;
        double k;
        double m0;
        double m1;
        double m2;
    };

    template <typename W>
    row as_row(const std::array<W, 5>& w) {
        return {static_cast<double>(w[0]), static_cast<double>(w[1]), static_cast<double>(w[2]),
                static_cast<double>(w[3]), static_cast<double>(w[4])};
    }

    template <typename S, std::size_t Sections>
    std::vector<row> rows_of(const catenae::svf_design<S, Sections>& d) {
        std::vector<row> rows;
        for (const auto& r : d.rows()) {
            rows.push_back(as_row(r));
        }
        return rows;
    }

    /// The mixes of one of the six plain responses for a section's k.
    inline std::array<double, 3> mixes_of(svf_response r, double k) {
        switch (r) {
        case svf_response::lowpass:
            return {0.0, 0.0, 1.0};
        case svf_response::highpass:
            return {1.0, -k, -1.0};
        case svf_response::bandpass:
            return {0.0, 1.0, 0.0};
        case svf_response::notch:
            return {1.0, -k, 0.0};
        case svf_response::allpass:
            return {1.0, -2.0 * k, 0.0};
        case svf_response::peak:
            return {1.0, -k, -2.0};
        case svf_response::bell:
        case svf_response::low_shelf:
        case svf_response::high_shelf:
        case svf_response::morph:
            break;
        }
        return {0.0, 0.0, 0.0};
    }

    /// The morph's mixes at a position: five stops a quarter apart, and between two their blend.
    inline std::array<double, 3> morph_of(double position, double k) {
        constexpr std::array<svf_response, 5> stops = {svf_response::lowpass, svf_response::bandpass,
                                                       svf_response::highpass, svf_response::notch,
                                                       svf_response::lowpass};
        const double                          p     = 4.0 * position;
        const std::size_t                     i     = std::min<std::size_t>(static_cast<std::size_t>(p), 3);
        const double                          t     = p - static_cast<double>(i);
        const std::array<double, 3>           a     = mixes_of(stops[i], k);
        const std::array<double, 3>           b     = mixes_of(stops[i + 1], k);
        return {a[0] + t * (b[0] - a[0]), a[1] + t * (b[1] - a[1]), a[2] + t * (b[2] - a[2])};
    }

    /// One section's row for a response at a corner, a Q, a gain and a position: the card's table.
    inline row row_of(svf_response r, double f, double q, double gain_db = 0.0, double position = 0.0) {
        const double g = std::tan(pi * f);
        const double a = std::pow(10.0, gain_db / 40.0);
        const double k = 1.0 / q;
        switch (r) {
        case svf_response::bell: {
            const double kb = 1.0 / (q * a);
            return {g, kb, 1.0, kb * (a * a - 1.0), 0.0};
        }
        case svf_response::low_shelf:
            return {g / std::sqrt(a), k, 1.0, k * (a - 1.0), a * a - 1.0};
        case svf_response::high_shelf:
            return {g * std::sqrt(a), k, a * a, k * (1.0 - a) * a, 1.0 - a * a};
        case svf_response::morph: {
            const std::array<double, 3> m = morph_of(position, k);
            return {g, k, m[0], m[1], m[2]};
        }
        case svf_response::lowpass:
        case svf_response::highpass:
        case svf_response::bandpass:
        case svf_response::notch:
        case svf_response::allpass:
        case svf_response::peak:
            break;
        }
        const std::array<double, 3> m = mixes_of(r, k);
        return {g, k, m[0], m[1], m[2]};
    }

    /// The numerator of a row over the prototype's s: n2, n1, n0.
    inline std::array<double, 3> numerator_of(const row& r) {
        return {r.m0, r.m0 * r.k + r.m1, r.m0 + r.m2};
    }

    /// A row as a biquad's b0, b1, b2, a1, a2.
    inline std::array<double, 5> biquad_of(const row& r) {
        const std::array<double, 3> n  = numerator_of(r);
        const double                g  = r.g;
        const double                a0 = 1.0 + r.k * g + g * g;
        return {(n[0] + n[1] * g + n[2] * g * g) / a0, (-2.0 * n[0] + 2.0 * n[2] * g * g) / a0,
                (n[0] - n[1] * g + n[2] * g * g) / a0, 2.0 * (g * g - 1.0) / a0, (1.0 - r.k * g + g * g) / a0};
    }

    /// A biquad's direct form I in double, over `in`.
    inline std::vector<double> direct_form(const std::array<double, 5>& c, const std::vector<double>& in) {
        std::vector<double> out(in.size());
        double              x1 = 0.0;
        double              x2 = 0.0;
        double              y1 = 0.0;
        double              y2 = 0.0;
        for (std::size_t n = 0; n < in.size(); ++n) {
            const double y = c[0] * in[n] + c[1] * x1 + c[2] * x2 - c[3] * y1 - c[4] * y2;
            x2             = x1;
            x1             = in[n];
            y2             = y1;
            y1             = y;
            out[n]         = y;
        }
        return out;
    }

    /// The prototype frequency of a section at `omega` radians a frame.
    inline double x_at(const row& r, double omega) {
        return std::tan(0.5 * omega) / r.g;
    }

    /// A section's power gain at its prototype frequency x, which may be infinite.
    inline double power_gain(const row& r, double x) {
        const std::array<double, 3> n = numerator_of(r);
        if (std::isinf(x)) {
            return n[0] * n[0];
        }
        const double x2 = x * x;
        return ((n[2] - n[0] * x2) * (n[2] - n[0] * x2) + n[1] * n[1] * x2)
               / ((1.0 - x2) * (1.0 - x2) + r.k * r.k * x2);
    }

    /// A section's phase at its prototype frequency x, in radians.
    inline double phase(const row& r, double x) {
        const std::array<double, 3> n = numerator_of(r);
        return std::atan2(n[1] * x, n[2] - n[0] * x * x) - std::atan2(r.k * x, 1.0 - x * x);
    }

    /// A cascade's gain in dB at `f` cycles a frame.
    inline double gain_db(const std::vector<row>& rows, double f) {
        double power = 1.0;
        for (const row& r : rows) {
            power *= power_gain(r, x_at(r, 2.0 * pi * f));
        }
        return 10.0 * std::log10(power);
    }

    /// A cascade's group delay in frames at `omega`, by a centred difference of its phase.
    inline double group_delay_by_phase(const std::vector<row>& rows, double omega, double h) {
        double sum = 0.0;
        for (const row& r : rows) {
            double d = phase(r, x_at(r, omega + h)) - phase(r, x_at(r, omega - h));
            while (d > pi) {
                d -= 2.0 * pi;
            }
            while (d < -pi) {
                d += 2.0 * pi;
            }
            sum += d;
        }
        return -sum / (2.0 * h);
    }

    /// A section's group delay in frames at its prototype frequency x, which may be infinite:
    /// the denominator's less the numerator's, by the bilinear map's slope.
    inline double delay_at(const row& r, double x) {
        const std::array<double, 3> n  = numerator_of(r);
        const double                n2 = n[0];
        const double                n1 = n[1];
        const double                n0 = n[2];
        const double                g  = r.g;
        if (std::isinf(x)) {
            // As x grows the two terms fall as 1 / x^2 and the slope grows as x^2: what is left
            // is the terms' coefficients of 1 / x^2.
            const double num = is(n2, 0.0) ? (is(n1, 0.0) ? 0.0 : n0 / n1) : n1 / n2;
            return (r.k - num) * g / 2.0;
        }
        const double x2  = x * x;
        const double den = r.k * (1.0 + x2) / ((1.0 - x2) * (1.0 - x2) + r.k * r.k * x2);
        const double mag = (n0 - n2 * x2) * (n0 - n2 * x2) + n1 * n1 * x2;
        const double num = mag > 0.0 ? n1 * (n0 + n2 * x2) / mag : 0.0;
        return (den - num) * (1.0 + g * g * x2) / (2.0 * g);
    }

    /// Where a response's nominal latency is taken: 0 is DC, 1 the corner, infinity Nyquist.
    inline double reference_of(svf_response r, double position) {
        if (r == svf_response::highpass) {
            return infinity;
        }
        if (r == svf_response::bandpass || (r == svf_response::morph && position <= 0.5)) {
            return 1.0;
        }
        return 0.0;
    }

    /// One frame of one section, as Simper's second listing writes it.
    template <typename T>
    T frame(const std::array<T, 5>& w, T a1, T a2, std::array<T, 2>& ic, T v0) {
        const T v3 = v0 - ic[1];
        const T v1 = a1 * ic[0] + a2 * v3;
        const T v2 = ic[1] + w[0] * v1;
        ic[0]      = T{2} * v1 - ic[0];
        ic[1]      = T{2} * v2 - ic[1];
        return w[2] * v0 + w[3] * v1 + w[4] * v2;
    }

    /// `a + b` and what the addition rounded away.
    template <typename T>
    T two_sum(T& sum, T term) {
        const T s    = sum + term;
        const T bb   = s - sum;
        const T lost = (sum - (s - bb)) + (term - bb);
        sum          = s;
        return lost;
    }

    /// Whether the C library's fma is fused: newlib's double one is a multiply and an add where
    /// the FPU has no double fused multiply-add (the Cortex-M33 and M4). Its operand is read
    /// through a volatile, so that the compiler does not fold the call.
    inline bool fma_is_fused() {
        volatile double one = 1.0;
        const double    a   = one + 9.313225746154785e-10; // 1 + 2^-30, whose square is not a double
        return std::fma(a, a, -(a * a)) > 0.0;             // 2^-60 where it is fused
    }

    /// What rounding `x y` to `p` lost, by Dekker's product of Veltkamp's halves: exact where
    /// nothing overflows or falls below the normal range.
    template <typename T>
    T product_error(T x, T y, T p) {
        const auto split =
            static_cast<T>(std::numeric_limits<T>::digits == 53 ? 134217729.0 : 4097.0); // 2^27 + 1, 2^12 + 1
        const T xs = split * x;
        const T xh = xs - (xs - x);
        const T xl = x - xh;
        const T ys = split * y;
        const T yh = ys - (ys - y);
        const T yl = y - yh;
        return ((xh * yh - p) + xh * yl + xl * yh) + xl * yl;
    }

    /// `1 - a1 - g a2` of three words, with the product's rounding recovered by a fused
    /// multiply-add, or by Dekker's product where the C library's is not fused, and each sum's
    /// by a two-sum: exact to the last place of the result.
    template <typename T>
    T half_damping(T g, T a1, T a2) {
        const T p    = g * a2;
        const T e    = fma_is_fused() ? std::fma(g, a2, -p) : product_error(g, a2, p);
        T       sum  = T{1};
        T       lost = two_sum(sum, -a1);
        lost += two_sum(sum, -p);
        lost += two_sum(sum, -e);
        return sum + lost;
    }

    /// A square matrix of up to eight rows, for a cascade's transition.
    struct matrix {
        std::size_t            n;
        std::array<double, 64> v;

        double& at(std::size_t r, std::size_t c) {
            return v[r * 8 + c];
        }

        double at(std::size_t r, std::size_t c) const {
            return v[r * 8 + c];
        }
    };

    inline matrix identity(std::size_t n) {
        matrix m{n, {}};
        for (std::size_t i = 0; i < n; ++i) {
            m.at(i, i) = 1.0;
        }
        return m;
    }

    inline matrix product(const matrix& a, const matrix& b) {
        matrix m{a.n, {}};
        for (std::size_t r = 0; r < a.n; ++r) {
            for (std::size_t c = 0; c < a.n; ++c) {
                double s = 0.0;
                for (std::size_t j = 0; j < a.n; ++j) {
                    s += a.at(r, j) * b.at(j, c);
                }
                m.at(r, c) = s;
            }
        }
        return m;
    }

    /// A matrix with its largest entry made 1, and the logarithm of what it was divided by.
    struct scaled {
        matrix m;
        double log_scale;
    };

    inline scaled rescaled(const matrix& m, double log_scale) {
        double top = 0.0;
        for (std::size_t r = 0; r < m.n; ++r) {
            for (std::size_t c = 0; c < m.n; ++c) {
                top = std::max(top, std::fabs(m.at(r, c)));
            }
        }
        if (!(top > 0.0)) {
            return {m, -infinity};
        }
        matrix out = m;
        for (double& x : out.v) {
            x /= top;
        }
        return {out, log_scale + std::log(top)};
    }

    inline scaled power(const matrix& t, std::size_t n) {
        scaled result = {identity(t.n), 0.0};
        scaled base   = {t, 0.0};
        while (n != 0) {
            if ((n & 1U) != 0) {
                result = rescaled(product(result.m, base.m), result.log_scale + base.log_scale);
            }
            base = rescaled(product(base.m, base.m), 2.0 * base.log_scale);
            n >>= 1U;
        }
        return result;
    }

    /// The logarithm of a scaled matrix's largest row sum.
    inline double log_norm(const scaled& s) {
        double top = 0.0;
        for (std::size_t r = 0; r < s.m.n; ++r) {
            double sum = 0.0;
            for (std::size_t c = 0; c < s.m.n; ++c) {
                sum += std::fabs(s.m.at(r, c));
            }
            top = std::max(top, sum);
        }
        return top > 0.0 ? s.log_scale + std::log(top) : -infinity;
    }

    /// The states of a cascade a frame on with no input, as the kernel computes them from the
    /// words a design holds: the transition, in double.
    template <typename S, std::size_t Sections>
    matrix transition_of(const catenae::svf_design<S, Sections>& d) {
        matrix                t{2 * Sections, {}};
        std::array<double, 8> u{}; // this section's input, as a row over the states before the frame
        for (std::size_t i = 0; i < Sections; ++i) {
            const row             w  = as_row(d.rows()[i]);
            const double          a1 = static_cast<double>(d.derived()[i][0]);
            const double          a2 = static_cast<double>(d.derived()[i][1]);
            const std::size_t     o  = 2 * i;
            std::array<double, 8> v3 = u;
            std::array<double, 8> v1{};
            std::array<double, 8> v2{};
            v3[o + 1] -= 1.0;
            for (std::size_t j = 0; j < 8; ++j) {
                v1[j] = a2 * v3[j];
            }
            v1[o] += a1;
            for (std::size_t j = 0; j < 8; ++j) {
                v2[j] = w.g * v1[j];
            }
            v2[o + 1] += 1.0;
            for (std::size_t j = 0; j < 8; ++j) {
                t.at(o, j)     = 2.0 * v1[j];
                t.at(o + 1, j) = 2.0 * v2[j];
                u[j]           = w.m0 * u[j] + w.m1 * v1[j] + w.m2 * v2[j];
            }
            t.at(o, o) -= 1.0;
            t.at(o + 1, o + 1) -= 1.0;
        }
        return t;
    }

    /// One past the last n at which the transition's n-th power has a row sum not below
    /// exp(-nepers): the frames the words' own decay takes, walked some periods of the lowest
    /// corner past the crossing so that a ringing norm is not caught on a dip.
    template <typename S, std::size_t Sections>
    std::size_t counted_tail(const catenae::svf_design<S, Sections>& d, double nepers) {
        const matrix t    = transition_of(d);
        const double goal = -nepers;
        std::size_t  hi   = 1;
        while (log_norm(power(t, hi)) >= goal) {
            hi *= 2;
        }
        std::size_t lo = hi / 2;
        while (hi - lo > 1) {
            const std::size_t mid = lo + (hi - lo) / 2;
            if (log_norm(power(t, mid)) >= goal) {
                lo = mid;
            }
            else {
                hi = mid;
            }
        }
        std::size_t last   = lo;
        double      period = 0.0;
        for (const auto& w : d.rows()) {
            period = std::max(period, pi / std::atan(static_cast<double>(w[0])));
        }
#if defined(CATENAE_TEST_EMULATED)
        const double longest = 4000.0;
#else
        const double longest = 40000.0;
#endif
        const auto walk = static_cast<std::size_t>(std::min(std::max(2048.0, 3.0 * period), longest));
        scaled     at   = power(t, hi);
        for (std::size_t n = hi; n < hi + walk; ++n) {
            if (log_norm(at) >= goal) {
                last = n;
            }
            at = rescaled(product(at.m, t), at.log_scale);
        }
        return last + 1;
    }

    /// A residue as a double, by its bits: a double stage's is float's smallest positive value,
    /// which a thread that flushes to zero reads as 0 in any arithmetic, a conversion included.
    inline double residue_of(float residue) {
        const std::uint32_t bits = catenae::detail::residue_bits(residue);
        if (((bits >> 23U) & 0xFFU) == 0) {
            return std::ldexp(static_cast<double>(bits & 0x7FFFFFU), -149);
        }
        return static_cast<double>(residue);
    }

    /// What a stage of zero input does from states near the largest its type holds: the last
    /// frame of its tail at which an output was above its residue, and the largest output over
    /// `after` frames more, as a multiple of the residue.
    struct decay {
        std::size_t last_above;
        double      after_over_residue;
    };

    template <typename S, std::size_t Sections>
    decay decay_of(const catenae::svf_design<S, Sections>& d, std::size_t after, double angle) {
        using stage_t = catenae::svf<S, 1, Sections>;
        const stage_t           stage(d);
        typename stage_t::state st{};
        catenae::no_workspace   ws{};
        stage.reset(st);
        // Near the largest: a state at the largest itself overflows in its first frame.
        const S large = std::numeric_limits<S>::max() / static_cast<S>(65536);
        for (std::size_t s = 0; s < Sections; ++s) {
            const double turn = angle + 0.7 * static_cast<double>(s);
            st.ic[0][s]       = {static_cast<S>(std::cos(turn)) * large, static_cast<S>(std::sin(turn)) * large};
        }
        const double          residue = residue_of(stage.flush_residue());
        constexpr std::size_t block   = 4096;
        const std::vector<S>  zeros(block, S{0});
        std::vector<S>        out(block);
        decay                 found = {0, 0.0};
        std::size_t           done  = 0;
        const std::size_t     tail  = stage.tail_frames();
        while (done < tail) {
            const std::size_t n = std::min(block, tail - done);
            static_cast<void>(
                stage.run(st, ws, catenae::span<const S>(zeros.data(), n), catenae::span<S>(out.data(), n)));
            for (std::size_t i = 0; i < n; ++i) {
                if (!(std::fabs(static_cast<double>(out[i])) <= residue)) {
                    found.last_above = done + i + 1;
                }
            }
            done += n;
        }
        done = 0;
        while (done < after) {
            const std::size_t n = std::min(block, after - done);
            static_cast<void>(
                stage.run(st, ws, catenae::span<const S>(zeros.data(), n), catenae::span<S>(out.data(), n)));
            for (std::size_t i = 0; i < n; ++i) {
                const double over = std::fabs(static_cast<double>(out[i])) / residue;
                found.after_over_residue =
                    over > found.after_over_residue || std::isnan(over) ? over : found.after_over_residue;
            }
            done += n;
        }
        return found;
    }

} // namespace svf_reference

#endif // CATENAE_TESTS_SVF_REFERENCE_H
