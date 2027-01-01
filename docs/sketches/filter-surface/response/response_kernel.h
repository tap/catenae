/// @file response_kernel.h
/// @brief The one reader: a recursive section's response and group delay at a point (a sketch).
//
// Copyright 2026 Timothy Place
//
// What `response_at()` and `group_delay_at()` read with, and what the designers of the mend take a
// latency from, so that one design states one delay at one frequency. It names no design: it takes
// the words a design holds, a biquad's rows or a state-variable section's row and derived pair.
//
// Every second-order section is a ratio of two quadratics in s = j x, x = tan(pi f):
//   H = (n0 + n1 s + n2 s^2) / (d0 + d1 s + d2 s^2).
// A biquad's come from its rows by z = (1 + s) / (1 - s) (Oppenheim and Schafer, 7.2):
//   n0 = b0 + b1 + b2, n1 = 2 (b0 - b2), n2 = b0 - b1 + b2, and 1, a1, a2 for the d's,
// each sum of three with what its additions rounded away (Knuth's two-sum), or exact in integers.
// A state-variable section's come from the words its frame runs on, h = 1 - a1 - g a2 their damping:
//   d0 = g a2, d1 = h, d2 = a1; n0 = (m0 + m2) g a2, n1 = m0 h + m1 a2, n2 = m0 a1,
// and n1 is exactly 0 where the row's own m0 k + m1 is 0: a high-pass, a notch and a peak have no
// middle term, which three roundings of a1, a2 and h would otherwise leave as a remainder.
// x is held as p / q. A frequency gives p = c R(c^2), q = (1 - c)(1 + c), c = 2 f, the library's own
// fit of the tangent in its two halves, so DC (p = 0) and Nyquist (q = 0) are points like any other
// and no maths library is called; a designer's scan gives {t, 1} for a tangent t it already has.
//
// SKETCH_RESPONSE_PLAIN_SUMS, defined, takes the sums of three left to right: the measurement's other
// arm (sums.cpp), not a mode to ship.

#ifndef CATENAE_DETAIL_RESPONSE_KERNEL_H
#define CATENAE_DETAIL_RESPONSE_KERNEL_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>

#include "catenae/check.h"
#include "catenae/detail/biquad_kernel.h"
#include "catenae/detail/control_tables.h"
#include "catenae/detail/svf_kernel.h"
#include "catenae/namespace.h"
#include "catenae/sample_format.h"
#include "catenae/shift.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// x = tan(pi f) as p / q.
    template <typename R>
    struct response_point {
        R p;
        R q;
    };

    /// |x|.
    template <typename R>
    constexpr R response_abs(R x) noexcept {
        return x < R{0} ? -x : x;
    }

    /// A finite frequency less its nearest whole number of cycles, -1/2 to 1/2: the response is
    /// periodic in 1, and at -f it is the conjugate of what it is at f. A value at or above
    /// 2^digits is a whole number of cycles in R, so it reads as 0. Both subtractions are exact.
    template <typename R>
    constexpr R response_folded(R f) noexcept {
        using whole_type = std::conditional_t<sizeof(R) == sizeof(float), std::int32_t, std::int64_t>;
        const R mag      = response_abs(f);
        if (mag <= static_cast<R>(0.5)) {
            return f;
        }
        const R whole_from = static_cast<R>(std::uint64_t{1} << static_cast<unsigned>(std::numeric_limits<R>::digits));
        if (!(mag < whole_from)) {
            return R{0};
        }
        const R rest = mag - static_cast<R>(static_cast<whole_type>(mag));
        const R near = rest > static_cast<R>(0.5) ? rest - R{1} : rest;
        return f < R{0} ? -near : near;
    }

    /// The point of a finite frequency in cycles per sample, folded, p taking the folded
    /// frequency's sign. It checks nothing: a designer, which has refused a frequency that is not
    /// finite by its own status, reads its reference here, and so links no handler for it.
    template <typename R>
    constexpr response_point<R> response_point_of(R f) noexcept {
        static_assert(std::is_same<R, float>::value || std::is_same<R, double>::value,
                      "catenae: a frequency is a float or a double, the type of what is returned");
        const R near = response_folded(f);
        const R c    = R{2} * response_abs(near);
        const R u    = c * c;
        R       acc  = R{0};
        if constexpr (std::is_same<R, float>::value) {
            const auto& r = k_tan_quotient_f32;
            acc           = r[r.size() - 1];
            for (std::size_t i = r.size() - 1; i-- > 0;) {
                acc = r[i] + acc * u;
            }
        }
        else {
            const auto& r = k_tan_quotient_f64;
            acc           = r[r.size() - 1];
            for (std::size_t i = r.size() - 1; i-- > 0;) {
                acc = r[i] + acc * u;
            }
        }
        return {near < R{0} ? -(c * acc) : c * acc, (R{1} - c) * (R{1} + c)};
    }

    /// The point of a caller's frequency: any finite one; one that is not finite fails
    /// `check::argument_out_of_range` at the boundary level.
    template <typename R>
    constexpr response_point<R> response_point_at(R f) noexcept {
        check_always(f <= std::numeric_limits<R>::max() && f >= -std::numeric_limits<R>::max(),
                     check::argument_out_of_range);
        return response_point_of(f);
    }

    /// c0 + c1 s + c2 s^2.
    template <typename R>
    using s_quadratic = std::array<R, 3>;

    /// A section, its numerator and its denominator.
    template <typename R>
    struct s_section {
        s_quadratic<R> n;
        s_quadratic<R> d;
    };

    /// a + b + c, rounded once: the two additions' errors are added back (Knuth's two-sum).
    template <typename T>
    constexpr T response_sum3(T a, T b, T c) noexcept {
#ifdef SKETCH_RESPONSE_PLAIN_SUMS
        return (a + b) + c;
#else
        const T s1 = a + b;
        const T b1 = s1 - a;
        const T e1 = (a - (s1 - b1)) + (b - b1);
        const T s2 = s1 + c;
        const T b2 = s2 - s1;
        const T e2 = (s1 - (s2 - b2)) + (c - b2);
        return s2 + (e1 + e2);
#endif
    }

    /// z0 + z1 z^-1 + z2 z^-2 in s: the sums in the wider of the words' type and R, or exact in
    /// integers (Q2.30), then rounded once to R.
    template <typename R, typename W>
    constexpr s_quadratic<R> quadratic_of(W z0, W z1, W z2) noexcept {
        if constexpr (std::is_integral<W>::value) {
            constexpr R        lsb = static_cast<R>(9.31322574615478515625e-10); // 2^-30
            const std::int64_t a = z0, b = z1, c = z2;
            return {static_cast<R>(a + b + c) * lsb, static_cast<R>(2 * (a - c)) * lsb,
                    static_cast<R>(a - b + c) * lsb};
        }
        else {
            using wide   = std::common_type_t<R, W>;
            const wide a = static_cast<wide>(z0);
            const wide b = static_cast<wide>(z1);
            const wide c = static_cast<wide>(z2);
            return {static_cast<R>(response_sum3(a, b, c)), static_cast<R>(wide{2} * (a - c)),
                    static_cast<R>(response_sum3(a, -b, c))};
        }
    }

    /// A biquad row's section.
    template <typename R, typename W>
    constexpr s_section<R> section_of(const biquad_row<W>& r) noexcept {
        constexpr W one = std::is_integral<W>::value ? static_cast<W>(1073741824) : W{1};
        return {quadratic_of<R>(r[0], r[1], r[2]), quadratic_of<R>(one, r[3], r[4])};
    }

    /// A state-variable section's, from the words a frame runs on: its row g, k, m0, m1, m2 and the
    /// held a1 and a2. Each word is W's own when it floats; in fixed point the row is Q5.26, a1 and
    /// a2 are Q1.30, and h is an integer of 56 fraction bits, exact. The middle term of the
    /// numerator is 0 where the row's m0 k, rounded to a word, is -m1: a product compared, which no
    /// compiler fuses with an addition.
    template <typename R, typename W>
    constexpr s_section<R> section_of_svf(const svf_row<W>& row, const svf_pair<W>& held) noexcept {
        const W g = row[0], k = row[1], m0 = row[2], m1 = row[3], m2 = row[4], a1 = held[0], a2 = held[1];
        if constexpr (std::is_integral<W>::value) {
            constexpr R        q26    = static_cast<R>(1.490116119384765625e-8);    // 2^-26
            constexpr R        q30    = static_cast<R>(9.31322574615478515625e-10); // 2^-30
            const std::int64_t both   = static_cast<std::int64_t>(m0) + m2;
            const std::int64_t turn   = static_cast<std::int64_t>(g) * a2;
            const std::int64_t half   = (std::int64_t{k_svf_pair_one} - a1) * std::int64_t{k_svf_row_one} - turn;
            const std::int64_t mk     = static_cast<std::int64_t>(m0) * k;      // Q10.52
            const std::int64_t word   = shift_right(mk + (std::int64_t{1} << 25), 26); // to Q5.26, half up
            const bool         middle = word != -static_cast<std::int64_t>(m1);
            const R            d0     = static_cast<R>(turn) * (q26 * q30);
            const R            d1     = static_cast<R>(half) * (q26 * q30);
            const R            d2     = static_cast<R>(a1) * q30;
            const R            in     = static_cast<R>(m0) * q26;
            const R            n1     = middle ? in * d1 + static_cast<R>(m1) * q26 * (static_cast<R>(a2) * q30) : R{0};
            return {{static_cast<R>(both) * q26 * d0, n1, in * d2}, {d0, d1, d2}};
        }
        else {
            const bool middle = !(m0 * k <= -m1 && m0 * k >= -m1);
            const R    d1     = static_cast<R>(svf_half_damping(g, a1, a2));
            const R    d0     = static_cast<R>(g) * static_cast<R>(a2);
            const R    d2     = static_cast<R>(a1);
            const R    in     = static_cast<R>(m0);
            const R    n1     = middle ? in * d1 + static_cast<R>(m1) * static_cast<R>(a2) : R{0};
            return {{static_cast<R>(m0 + m2) * d0, n1, in * d2}, {d0, d1, d2}};
        }
    }

    template <typename R>
    constexpr complex<R> response_product(complex<R> a, complex<R> b) noexcept {
        return {a.re * b.re - a.im * b.im, a.re * b.im + a.im * b.re};
    }

    /// The section's response at the point.
    template <typename R>
    constexpr complex<R> section_response(const s_section<R>& s, response_point<R> at) noexcept {
        const R qq  = at.q * at.q;
        const R pp  = at.p * at.p;
        const R pq  = at.p * at.q;
        const R nr  = s.n[0] * qq - s.n[2] * pp;
        const R ni  = s.n[1] * pq;
        const R dr  = s.d[0] * qq - s.d[2] * pp;
        const R di  = s.d[1] * pq;
        const R inv = R{1} / (dr * dr + di * di);
        return {(nr * dr + ni * di) * inv, (ni * dr - nr * di) * inv};
    }

    /// The section's power gain at the point.
    template <typename R>
    constexpr R section_power(const s_section<R>& s, response_point<R> at) noexcept {
        const R qq = at.q * at.q;
        const R pp = at.p * at.p;
        const R pq = at.p * at.q;
        const R nr = s.n[0] * qq - s.n[2] * pp;
        const R ni = s.n[1] * pq;
        const R dr = s.d[0] * qq - s.d[2] * pp;
        const R di = s.d[1] * pq;
        return (nr * nr + ni * ni) / (dr * dr + di * di);
    }

    /// The delay of a denominator's phase, in frames: its poles are inside the circle, so it is
    /// nowhere 0.
    template <typename R>
    constexpr R denominator_delay(const s_quadratic<R>& c, response_point<R> at) noexcept {
        const R qq = at.q * at.q;
        const R pp = at.p * at.p;
        const R re = c[0] * qq - c[2] * pp;
        const R im = c[1] * (at.p * at.q);
        return c[1] * (c[0] * qq + c[2] * pp) / (re * re + im * im) * (qq + pp) * static_cast<R>(0.5);
    }

    /// The same of a numerator, which may be 0 at the point: there, and where it is nothing beside
    /// its own terms at the point (within 8 of R's epsilon of them: a zero on the circle whose
    /// angle the point's rounding only just misses), it is the limit. Of a single zero at DC that is
    /// c2 / (2 c1), at Nyquist c0 / (2 c1); of a pair of zeros on the circle, or two at DC or at
    /// Nyquist, 0, the phase only jumping there. A numerator with no middle term has no delay
    /// anywhere.
    template <typename R>
    constexpr R numerator_delay(const s_quadratic<R>& c, response_point<R> at) noexcept {
        if (!(c[1] > R{0} || c[1] < R{0})) {
            return R{0};
        }
        const R qq    = at.q * at.q;
        const R pp    = at.p * at.p;
        const R pq    = at.p * at.q;
        const R re    = c[0] * qq - c[2] * pp;
        const R im    = c[1] * pq;
        const R mag   = re * re + im * im;
        const R terms = response_abs(c[0]) * qq + response_abs(c[2]) * pp + response_abs(im);
        const R small = static_cast<R>(8) * std::numeric_limits<R>::epsilon() * terms;
        if (!(mag > small * small)) {
            if (!(pq > R{0} || pq < R{0})) {
                return (pp < qq ? c[2] : c[0]) / (c[1] + c[1]);
            }
            return R{0};
        }
        return c[1] * (c[0] * qq + c[2] * pp) / mag * (qq + pp) * static_cast<R>(0.5);
    }

    template <typename R>
    constexpr R section_delay(const s_section<R>& s, response_point<R> at) noexcept {
        return denominator_delay(s.d, at) - numerator_delay(s.n, at);
    }

    /// A cascade of biquad rows at a point: its response, its power gain and its delay.
    template <typename R, typename W>
    constexpr complex<R> biquad_rows_response(const biquad_row<W>* rows, std::size_t count,
                                              response_point<R> at) noexcept {
        complex<R> h = {R{1}, R{0}};
        for (std::size_t i = 0; i < count; ++i) {
            h = response_product(h, section_response(section_of<R>(rows[i]), at));
        }
        return h;
    }

    template <typename R, typename W>
    constexpr R biquad_rows_delay(const biquad_row<W>* rows, std::size_t count, response_point<R> at) noexcept {
        R sum = R{0};
        for (std::size_t i = 0; i < count; ++i) {
            sum += section_delay(section_of<R>(rows[i]), at);
        }
        return sum;
    }

    /// A cascade of state-variable sections at a point, from their rows and held pairs.
    template <typename R, typename W>
    constexpr complex<R> svf_rows_response(const svf_row<W>* rows, const svf_pair<W>* held, std::size_t count,
                                           response_point<R> at) noexcept {
        complex<R> h = {R{1}, R{0}};
        for (std::size_t i = 0; i < count; ++i) {
            h = response_product(h, section_response(section_of_svf<R>(rows[i], held[i]), at));
        }
        return h;
    }

    template <typename R, typename W>
    constexpr R svf_rows_delay(const svf_row<W>* rows, const svf_pair<W>* held, std::size_t count,
                               response_point<R> at) noexcept {
        R sum = R{0};
        for (std::size_t i = 0; i < count; ++i) {
            sum += section_delay(section_of_svf<R>(rows[i], held[i]), at);
        }
        return sum;
    }

} // namespace detail


CATENAE_END_NAMESPACE

#endif // CATENAE_DETAIL_RESPONSE_KERNEL_H
