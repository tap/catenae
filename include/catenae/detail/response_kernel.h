/// @file response_kernel.h
/// @brief What a recursive section reads at a point of the unit circle, from the words a design
/// holds: its power gain and its group delay.
///
/// Every designer that states a latency reads it here, so a design states the delay of the words
/// it holds and one design has one delay at one frequency. The kernel names no design: it takes a
/// biquad's row, or a state-variable section's row with its held `a1` and `a2`.
///
/// A point is x = tan(pi f), held as p / q. A frequency gives p = c R(c^2) and q = (1 - c)(1 + c)
/// at c = 2 f, the library's own fit of the tangent (`catenae/detail/control_tables.h`), so DC
/// (p = 0) and Nyquist (q = 0) are points like any other and no maths library is called. A
/// frequency outside 0 to 1/2 is folded: the response is periodic in 1 and even in f.
///
/// A section is a ratio of two quadratics in s = j x, (n0 + n1 s + n2 s^2) / (d0 + d1 s + d2 s^2).
/// A biquad's row b0, b1, b2, a1, a2 gives them by z = (1 + s) / (1 - s) (Oppenheim and Schafer,
/// "Discrete-Time Signal Processing", 3rd ed., 7.2): n0 = b0 + b1 + b2, n1 = 2 (b0 - b2),
/// n2 = b0 - b1 + b2, and the same of 1, a1, a2. Each sum of three is made with what its additions
/// rounded away (Knuth, "The Art of Computer Programming", vol. 2, 4.2.2, theorem B), in the wider
/// of the row's type and the reader's; a Q2.30 row's are exact in integers. A state-variable
/// section's words g, k, m0, m1, m2, a1 and a2 give, with h = 1 - a1 - g a2 as the kernel's own
/// `svf_half_damping` has it: d0 = g a2, d1 = h, d2 = a1; n0 = (m0 + m2) g a2, n1 = m0 h + m1 a2,
/// n2 = m0 a1. Its n1 is exactly 0 where the row's own m0 k + m1 is 0, in fixed point where m0 k
/// rounded to a word is -m1: a high-pass, a notch, a peak and a morph from its high-pass to its
/// notch have no middle term, where the roundings of a1, a2 and h leave the running filter a
/// remainder, percents of a float design's delay at the lowest corners and the highest.
///
/// The power gain is |n|^2 / |d|^2 at the point. The delay, in frames, is the denominator's less
/// the numerator's, each c1 (c0 q^2 + c2 p^2) / |c|^2 times (q^2 + p^2) / 2, the bilinear map's
/// dx / d omega. Where a numerator is 0 at the point its delay is the limit there: with a zero at
/// DC c2 / (2 c1), with one at Nyquist c0 / (2 c1), and 0 of a pair of zeros on the circle, whose
/// middle term is 0, where the phase only jumps. A zero beside the circle takes no limit: its
/// delay is its words', as large as 1 over its distance, whatever the squares underflow to.
///
/// | Contract  |                                                                                        |
/// |-----------|----------------------------------------------------------------------------------------|
/// | Point     | `response_point_of(f)`: tan(pi f) as p / q by the tangent's fit, f folded into 0 to 1/2 |
/// | Section   | `section_of<R>(row)`, `section_of_svf<R>(row, held)`: two quadratics in s, read in R   |
/// | Words     | a row in float, double or Q2.30; a state-variable row in float, double or Q5.26, Q1.30 |
/// | Readings  | `section_power`, `section_delay`, and `section_read`, both at once, the same bits      |
/// | Cascade   | `sections_delay`: the sections' delays added in the order they run, from 0             |
/// | Reader    | R, float or double; no maths library, no check, a constant expression                  |
/// | Limits    | a float reading of a corner near 0; a numerator's middle term read as 0                |
///
/// Its requirements, @reqref{CAT-RESPONSE-KERNEL-001} to @reqref{CAT-RESPONSE-KERNEL-007}, are in
/// `requirements/response_kernel.sdoc`, its limits @reqref{CAT-RESPONSE-KERNEL-006} and
/// @reqref{CAT-RESPONSE-KERNEL-007}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_DETAIL_RESPONSE_KERNEL_H
#define CATENAE_DETAIL_RESPONSE_KERNEL_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>

#include "catenae/compiler.h"
#include "catenae/detail/biquad_kernel.h"
#include "catenae/detail/control_tables.h"
#include "catenae/detail/svf_kernel.h"
#include "catenae/namespace.h"
#include "catenae/shift.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// x = tan(pi f) as p / q: DC is p = 0, Nyquist q = 0.
    template <typename R>
    struct response_point {
        R p;
        R q;
    };

    /// |x|.
    template <typename R>
    constexpr R response_magnitude(R x) noexcept {
        return x < R{0} ? -x : x;
    }

    /// Whether x is 0, compared as no float compares unsafely.
    template <typename R>
    constexpr bool response_is_zero(R x) noexcept {
        return !(x > R{0}) && !(x < R{0});
    }

    /// A finite frequency less its nearest whole number of cycles, -1/2 to 1/2. A magnitude of
    /// 2^digits or more is a whole number of cycles in R and reads as 0. Each subtraction is exact.
    template <typename R>
    constexpr R response_folded(R f) noexcept {
        using whole_type = std::conditional_t<sizeof(R) == sizeof(float), std::int32_t, std::int64_t>;
        const R mag      = detail::response_magnitude(f);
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
    /// frequency's sign. It checks nothing: a designer has refused a frequency that is not finite
    /// by its own status, and links no handler for its reference.
    template <typename R>
    constexpr response_point<R> response_point_of(R f) noexcept {
        static_assert(std::is_same<R, float>::value || std::is_same<R, double>::value,
                      "catenae: a response is read in float or in double");
        const R near = detail::response_folded(f);
        const R c    = R{2} * detail::response_magnitude(near);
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

    /// c0 + c1 s + c2 s^2.
    template <typename R>
    using s_quadratic = std::array<R, 3>;

    /// A section: its numerator and its denominator.
    template <typename R>
    struct s_section {
        s_quadratic<R> n;
        s_quadratic<R> d;
    };

    /// a + b + c, rounded once: what the two additions rounded away is added back.
    template <typename T>
    constexpr T response_sum3(T a, T b, T c) noexcept {
        const T s1 = a + b;
        const T b1 = s1 - a;
        const T e1 = (a - (s1 - b1)) + (b - b1);
        const T s2 = s1 + c;
        const T b2 = s2 - s1;
        const T e2 = (s1 - (s2 - b2)) + (c - b2);
        return s2 + (e1 + e2);
    }

    /// z0 + z1 z^-1 + z2 z^-2 as a quadratic in s: the sums in the wider of the words' type and
    /// R, or exact in integers for Q2.30 words, then rounded once to R.
    template <typename R, typename W>
    constexpr s_quadratic<R> quadratic_of(W z0, W z1, W z2) noexcept {
        if constexpr (std::is_integral<W>::value) {
            constexpr R        lsb = static_cast<R>(9.31322574615478515625e-10); // 2^-30
            const std::int64_t a   = z0;
            const std::int64_t b   = z1;
            const std::int64_t c   = z2;
            return {static_cast<R>(a + b + c) * lsb, static_cast<R>(2 * (a - c)) * lsb,
                    static_cast<R>(a - b + c) * lsb};
        }
        else {
            using sum_type   = std::common_type_t<R, W>;
            const sum_type a = static_cast<sum_type>(z0);
            const sum_type b = static_cast<sum_type>(z1);
            const sum_type c = static_cast<sum_type>(z2);
            return {static_cast<R>(detail::response_sum3(a, b, c)), static_cast<R>(sum_type{2} * (a - c)),
                    static_cast<R>(detail::response_sum3(a, -b, c))};
        }
    }

    /// A biquad row's section: the row in float, in double, or Q2.30 in an int32.
    template <typename R, typename W>
    constexpr s_section<R> section_of(const biquad_row<W>& r) noexcept {
        constexpr W one = std::is_integral<W>::value ? static_cast<W>(1073741824) : W{1};
        return {detail::quadratic_of<R, W>(r[0], r[1], r[2]), detail::quadratic_of<R, W>(one, r[3], r[4])};
    }

    /// Whether a state-variable row's numerator is read with a middle term of exactly 0: where the
    /// row's own m0 k + m1 is 0, in fixed point where m0 k rounded to a Q5.26 word is -m1, so for a
    /// high-pass, a notch, a peak and a morph from its high-pass to its notch. Asked of a product compared, which no
    /// compiler fuses with an addition. It is the one place that says so: answering false here reads every row with the
    /// remainder that the roundings of a1, a2 and h leave the running filter.
    template <typename W>
    constexpr bool svf_middle_is_zero(W k, W m0, W m1) noexcept {
        if constexpr (std::is_integral<W>::value) {
            const std::int64_t mk   = static_cast<std::int64_t>(m0) * k;                     // Q10.52
            const std::int64_t word = shift_right(mk + shift_left(std::int64_t{1}, 25), 26); // Q5.26, half up
            return word == -static_cast<std::int64_t>(m1);
        }
        else {
            const W mk = m0 * k;
            return mk <= -m1 && mk >= -m1;
        }
    }

    /// A state-variable section's, from the words a frame runs on: its row g, k, m0, m1, m2 and
    /// the held a1 and a2, its sums in the wider of W and R when it floats; in fixed point the row
    /// is Q5.26, a1 and a2 are Q1.30, and h is an integer of 56 fraction bits, exact.
    template <typename R, typename W>
    constexpr s_section<R> section_of_svf(const svf_row<W>& row, const svf_pair<W>& held) noexcept {
        const W g  = row[0];
        const W k  = row[1];
        const W m0 = row[2];
        const W m1 = row[3];
        const W m2 = row[4];
        const W a1 = held[0];
        const W a2 = held[1];
        if constexpr (std::is_integral<W>::value) {
            constexpr R        q26  = static_cast<R>(1.490116119384765625e-8);    // 2^-26
            constexpr R        q30  = static_cast<R>(9.31322574615478515625e-10); // 2^-30
            const std::int64_t both = static_cast<std::int64_t>(m0) + m2;
            const std::int64_t turn = static_cast<std::int64_t>(g) * a2;
            const std::int64_t half = (std::int64_t{k_svf_pair_one} - a1) * std::int64_t{k_svf_row_one} - turn;
            const bool         bare = detail::svf_middle_is_zero(k, m0, m1);
            const R            d0   = static_cast<R>(turn) * (q26 * q30);
            const R            d1   = static_cast<R>(half) * (q26 * q30);
            const R            d2   = static_cast<R>(a1) * q30;
            const R            in   = static_cast<R>(m0) * q26;
            const R            n1   = bare ? R{0} : in * d1 + static_cast<R>(m1) * q26 * (static_cast<R>(a2) * q30);
            return {{static_cast<R>(both) * q26 * d0, n1, in * d2}, {d0, d1, d2}};
        }
        else {
            using sum_type  = std::common_type_t<R, W>;
            const bool bare = detail::svf_middle_is_zero(k, m0, m1);
            const R    d1 = static_cast<R>(detail::svf_half_damping(static_cast<sum_type>(g), static_cast<sum_type>(a1),
                                                                    static_cast<sum_type>(a2)));
            const R    d0 = static_cast<R>(g) * static_cast<R>(a2);
            const R    d2 = static_cast<R>(a1);
            const R    in = static_cast<R>(m0);
            const R    n1 = bare ? R{0} : in * d1 + static_cast<R>(m1) * static_cast<R>(a2);
            return {{static_cast<R>(static_cast<sum_type>(m0) + static_cast<sum_type>(m2)) * d0, n1, in * d2},
                    {d0, d1, d2}};
        }
    }

    /// What every quadratic reads of a point: q^2, p^2, p q, and (q^2 + p^2) / 2.
    template <typename R>
    struct response_terms {
        R qq;
        R pp;
        R pq;
        R warp;
    };

    template <typename R>
    constexpr response_terms<R> response_terms_of(response_point<R> at) noexcept {
        const R qq = at.q * at.q;
        const R pp = at.p * at.p;
        return {qq, pp, at.p * at.q, (qq + pp) * static_cast<R>(0.5)};
    }

    /// A quadratic at a point: c0 q^2 and c2 p^2, its imaginary part c1 p q, and its square
    /// magnitude.
    template <typename R>
    struct quadratic_reading {
        R low;
        R high;
        R im;
        R mag;
    };

    template <typename R>
    constexpr quadratic_reading<R> quadratic_read(const s_quadratic<R>& c, const response_terms<R>& at) noexcept {
        const R low  = c[0] * at.qq;
        const R high = c[2] * at.pp;
        const R re   = low - high;
        const R im   = c[1] * at.pq;
        return {low, high, im, re * re + im * im};
    }

    /// The delay of a denominator's phase, in frames: its roots are off the circle, so it is
    /// nowhere 0.
    template <typename R>
    constexpr R denominator_delay(const s_quadratic<R>& c, const quadratic_reading<R>& q,
                                  const response_terms<R>& at) noexcept {
        return c[1] * (q.low + q.high) / q.mag * at.warp;
    }

    /// The delay of a numerator whose square magnitude is 0 at the point, or so small or so large
    /// that its squares lose digits there. Its coefficients are taken as parts of the largest,
    /// so nothing below leaves the type's range. Where one of its zeros is at DC (c0 of 0) it is s
    /// times c1 + c2 s, where one is at Nyquist (c2 of 0) it is c0 + c1 s, and the delay is that of
    /// the factor which is not 0 there: c2 / (2 c1) at DC and c0 / (2 c1) at Nyquist. A pair
    /// of zeros elsewhere on the circle has no middle term and is not asked here, so any other
    /// numerator is a zero beside the circle, and its delay is its own, however large.
    template <typename R>
    CATENAE_NOINLINE constexpr R numerator_delay_at_edge(const s_quadratic<R>&    c,
                                                         const response_terms<R>& at) noexcept {
        const bool no_low  = detail::response_is_zero(c[0]);
        const bool no_high = detail::response_is_zero(c[2]);
        if (detail::response_is_zero(at.pq) && (at.pp < at.qq ? no_low : no_high)) {
            return (at.pp < at.qq ? c[2] : c[0]) / (c[1] + c[1]);
        }
        R most = detail::response_magnitude(c[1]);
        for (const R part : {detail::response_magnitude(c[0]), detail::response_magnitude(c[2])}) {
            most = part > most ? part : most;
        }
        const R c0 = c[0] / most;
        const R c1 = c[1] / most;
        const R c2 = c[2] / most;
        if (no_low || no_high) {
            const R first = no_low ? c1 : c0; // the factor first + second s
            const R other = no_low ? c2 : c1;
            const R mag   = first * first * at.qq + other * other * at.pp;
            return mag > R{0} ? first * other * at.warp / mag : R{0};
        }
        const R low  = c0 * at.qq;
        const R high = c2 * at.pp;
        const R re   = low - high;
        const R im   = c1 * at.pq;
        const R size = detail::response_magnitude(re) > detail::response_magnitude(im) ? detail::response_magnitude(re)
                                                                                       : detail::response_magnitude(im);
        if (!(size > R{0})) {
            return R{0};
        }
        const R x = re / size;
        const R y = im / size;
        return c1 / size * (low + high) * at.warp / size / (x * x + y * y);
    }

    /// The same of a numerator, which may be 0 at the point, where it is the limit of the delay
    /// beside it, and only there: a zero beside the circle has the delay it has. A numerator with
    /// no middle term, a pair of zeros on the circle among them, has no delay anywhere.
    template <typename R>
    constexpr R numerator_delay(const s_quadratic<R>& c, const quadratic_reading<R>& q,
                                const response_terms<R>& at) noexcept {
        if (detail::response_is_zero(c[1])) {
            return R{0};
        }
        // Between these a square magnitude has every digit, whatever its smaller part lost.
        constexpr R least = std::numeric_limits<R>::min() / std::numeric_limits<R>::epsilon();
        constexpr R most  = std::numeric_limits<R>::max() * std::numeric_limits<R>::epsilon();
        if (!(q.mag >= least && q.mag <= most)) {
            return detail::numerator_delay_at_edge(c, at);
        }
        return c[1] * (q.low + q.high) / q.mag * at.warp;
    }

    /// A section's power gain and its delay at a point.
    template <typename R>
    struct section_reading {
        R power;
        R delay;
    };

    /// Both at once: the delay's two square magnitudes are the power's.
    template <typename R>
    constexpr section_reading<R> section_read(const s_section<R>& s, const response_terms<R>& at) noexcept {
        const quadratic_reading<R> n = detail::quadratic_read(s.n, at);
        const quadratic_reading<R> d = detail::quadratic_read(s.d, at);
        return {n.mag / d.mag, detail::denominator_delay(s.d, d, at) - detail::numerator_delay(s.n, n, at)};
    }

    /// The section's power gain at the point.
    template <typename R>
    constexpr R section_power(const s_section<R>& s, const response_terms<R>& at) noexcept {
        return detail::quadratic_read(s.n, at).mag / detail::quadratic_read(s.d, at).mag;
    }

    /// The section's delay at the point, in frames.
    template <typename R>
    constexpr R section_delay(const s_section<R>& s, const response_terms<R>& at) noexcept {
        return detail::denominator_delay(s.d, detail::quadratic_read(s.d, at), at)
               - detail::numerator_delay(s.n, detail::quadratic_read(s.n, at), at);
    }

    /// A cascade's delay at the point: its sections' added in the order they run, from 0.
    template <typename R>
    constexpr R sections_delay(const s_section<R>* sections, std::size_t count, const response_terms<R>& at) noexcept {
        R sum = R{0};
        for (std::size_t s = 0; s < count; ++s) {
            sum += detail::section_delay(sections[s], at);
        }
        return sum;
    }

    /// A cascade's power gain at the point: its sections' multiplied in the order they run, from 1.
    template <typename R>
    constexpr R sections_power(const s_section<R>* sections, std::size_t count, const response_terms<R>& at) noexcept {
        R out = R{1};
        for (std::size_t s = 0; s < count; ++s) {
            out *= detail::section_power(sections[s], at);
        }
        return out;
    }

} // namespace detail


CATENAE_END_NAMESPACE

#endif // CATENAE_DETAIL_RESPONSE_KERNEL_H
