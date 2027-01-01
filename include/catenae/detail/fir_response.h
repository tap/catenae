/// @file fir_response.h
/// @brief What the taps of an FIR read at a frequency: their sum and its group delay, each sum
/// carried in two words of the reader's type.
///
/// An FIR's response is its taps' polynomial P at w = e^(-j 2 pi f), by Horner's rule, and its delay
/// Re(w P'(w) / P(w)). Both are sums that can cancel to nothing, in a stopband and at a zero, and a
/// delay divides by what is left of one; so each sum is a value and what its roundings left out, a
/// pair of R (Knuth, "The Art of Computer Programming", vol. 2, 4.2.2; Dekker, "A floating-point
/// technique for extending the available precision", Numerische Mathematik 18, 1971), and w is a pair
/// too: from the tangent's fit for `double`, evaluated in pairs, so that a late tap's turn keeps its
/// digits and w is on the circle to twice R's. A word of a tap is taken whole, whatever R. Contraction
/// must be off for the second word to be what was rounded away; fused, part of it is counted twice.
///
/// P and its derivatives over their factorials come of Horner's rule run on its own partial sums
/// (Horner's shifted polynomial, Knuth, vol. 2, 4.6.4), with a bound on each's rounding beside it.
/// With a_m the m-th, a zero of multiplicity m on the circle leaves m / 2 frames and
/// Re(w a_(m+1) / a_m) of the rest. So where the bound on the plain quotient is out of sight it is the
/// delay; and where it is not, by a zero on the circle or a hair from one, the limit of the zeros
/// the sums show is taken if it stands within that bound, and the quotient if it does not: a zero
/// beside the circle has a delay far outside it.
///
/// | Contract | |
/// |---------|----------------------------------------------------------------------------------------|
/// | Sum      | `fir_response_sum<R>(taps, count, f)`: P at a finite f, in the taps' own units         |
/// | Delay    | `fir_response_delay<R>(taps, count, f)`: in frames, of taps in `float`, `double` or an integer |
/// | Reader   | R, `float` or `double`; no maths library, no check, a constant expression              |
/// | Zeros    | up to three together on the circle; one within some R epsilons squared of it is on it  |
///
/// It is private; what it promises is `catenae/response.h`'s, @reqref{CAT-RESPONSE-013},
/// @reqref{CAT-RESPONSE-014}, @reqref{CAT-RESPONSE-019} and @reqref{CAT-RESPONSE-020}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_DETAIL_FIR_RESPONSE_H
#define CATENAE_DETAIL_FIR_RESPONSE_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>

#include "catenae/compiler.h"
#include "catenae/detail/control_tables.h"
#include "catenae/detail/response_kernel.h"
#include "catenae/namespace.h"
#include "catenae/sample_format.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// A number in two words, `low` what `high` leaves out.
    template <typename R>
    struct response_pair {
        R high;
        R low;
    };

    /// `high + low` as a pair, `low` being no larger.
    template <typename R>
    constexpr response_pair<R> pair_of(R high, R low) noexcept {
        const R sum = high + low;
        return {sum, low - (sum - high)};
    }

    /// a + b, exactly.
    template <typename R>
    constexpr response_pair<R> pair_sum(R a, R b) noexcept {
        const R sum = a + b;
        const R own = sum - a;
        return {sum, (a - (sum - own)) + (b - own)};
    }

    /// A number as two halves of its digits, whose products are exact (Veltkamp's split).
    template <typename R>
    constexpr response_pair<R> pair_halves(R a) noexcept {
        constexpr R factor = std::is_same<R, float>::value ? static_cast<R>(4097) : static_cast<R>(134217729);
        const R     wide   = factor * a;
        const R     high   = wide - (wide - a);
        return {high, a - high};
    }

    /// a times b, exactly, from each and its halves.
    template <typename R>
    constexpr response_pair<R> pair_product(R a, response_pair<R> in_a, R b, response_pair<R> in_b) noexcept {
        const R product = a * b;
        return {product, ((in_a.high * in_b.high - product) + in_a.high * in_b.low + in_a.low * in_b.high)
                             + in_a.low * in_b.low};
    }

    template <typename R>
    constexpr response_pair<R> pair_minus(response_pair<R> a) noexcept {
        return {-a.high, -a.low};
    }

    template <typename R>
    constexpr response_pair<R> pair_add(response_pair<R> a, response_pair<R> b) noexcept {
        const response_pair<R> sum = detail::pair_sum(a.high, b.high);
        return detail::pair_of(sum.high, sum.low + (a.low + b.low));
    }

    template <typename R>
    constexpr response_pair<R> pair_multiply(response_pair<R> a, response_pair<R> b) noexcept {
        const response_pair<R> product =
            detail::pair_product(a.high, detail::pair_halves(a.high), b.high, detail::pair_halves(b.high));
        return detail::pair_of(product.high, product.low + (a.high * b.low + a.low * b.high));
    }

    template <typename R>
    constexpr response_pair<R> pair_divide(response_pair<R> a, response_pair<R> b) noexcept {
        const R                quotient = a.high / b.high;
        const response_pair<R> rest =
            detail::pair_add(a, detail::pair_minus(detail::pair_multiply(b, response_pair<R>{quotient, R{0}})));
        return detail::pair_of(quotient, (rest.high + rest.low) / b.high);
    }

    /// A complex number in pairs.
    template <typename R>
    struct response_complex_pair {
        response_pair<R> re;
        response_pair<R> im;
    };

    /// |re| + |im|, which is the magnitude to within a factor of the root of 2.
    template <typename R>
    constexpr R pair_size(const response_complex_pair<R>& z) noexcept {
        return detail::response_magnitude(z.re.high) + detail::response_magnitude(z.im.high);
    }

    /// The tangent's quotient for `double` in pairs of R, made where this is compiled, so that no
    /// double is left to a reading in float.
    template <typename R>
    constexpr std::array<response_pair<R>, k_tan_quotient_f64.size()> tan_quotient_pairs() noexcept {
        std::array<response_pair<R>, k_tan_quotient_f64.size()> out{};
        for (std::size_t i = 0; i < out.size(); ++i) {
            const double whole = k_tan_quotient_f64[i];
            const R      high  = static_cast<R>(whole);
            out[i]             = {high, static_cast<R>(whole - static_cast<double>(high))};
        }
        return out;
    }

    /// e^(-j 2 pi f) of a finite f, exactly at DC, Nyquist and a quarter: with p / q the tangent of
    /// pi f, (q - p)(q + p) - 2 j p q over q^2 + p^2.
    template <typename R>
    constexpr response_complex_pair<R> fir_turn(R f) noexcept {
        constexpr auto quotient = detail::tan_quotient_pairs<R>();
        const R        near     = detail::response_folded(f);
        const R        c        = R{2} * detail::response_magnitude(near);
        const R        sign     = near < R{0} ? R{-1} : R{1};
        if (detail::response_is_zero(c - static_cast<R>(0.5))) {
            return {{R{0}, R{0}}, {-sign, R{0}}};
        }
        const response_pair<R> square = detail::pair_product(c, detail::pair_halves(c), c, detail::pair_halves(c));
        response_pair<R>       acc    = quotient[quotient.size() - 1];
        for (std::size_t i = quotient.size() - 1; i-- > 0;) {
            acc = detail::pair_add(detail::pair_multiply(acc, square), quotient[i]);
        }
        const response_pair<R> p   = detail::pair_multiply(acc, response_pair<R>{c, R{0}});
        const response_pair<R> q   = detail::pair_multiply(detail::pair_sum(R{1}, -c), detail::pair_sum(R{1}, c));
        const response_pair<R> pq  = detail::pair_multiply(p, q);
        const response_pair<R> all = detail::pair_add(detail::pair_multiply(p, p), detail::pair_multiply(q, q));
        const response_pair<R> re  = detail::pair_divide(
            detail::pair_multiply(detail::pair_add(q, detail::pair_minus(p)), detail::pair_add(q, p)), all);
        const response_pair<R> im = detail::pair_divide(detail::pair_add(pq, pq), all);
        return {re, {-sign * im.high, -sign * im.low}};
    }

    /// A tap in a pair of R, whole: an integer of 32 bits and a double are more than a float holds.
    template <typename R, typename C>
    constexpr response_pair<R> fir_tap_pair(C tap) noexcept {
        const R high = static_cast<R>(tap);
        if constexpr (std::is_integral<C>::value) {
            return {high, static_cast<R>(std::int64_t{tap} - static_cast<std::int64_t>(high))};
        }
        else {
            return {high, static_cast<R>(tap - static_cast<C>(high))};
        }
    }

    /// P, P' / 1!, P'' / 2! and on at a point, and how far the rounding may have taken each.
    template <typename R, std::size_t Order>
    struct fir_expansion {
        std::array<response_complex_pair<R>, Order> a{};
        std::array<R, Order>                        bound{};
    };

    /// The taps' polynomial expanded about w: each tap, last first, takes every sum times w, and adds
    /// to each what the one below it was and to the first the tap. A step leaves out no more than 8 of
    /// R's epsilon squared of the sum it makes, and w's own roundings are in that.
    template <std::size_t Order, typename R, typename C>
    constexpr fir_expansion<R, Order> fir_expand(const C* taps, std::size_t count,
                                                 const response_complex_pair<R>& w) noexcept {
        constexpr R epsilon = std::numeric_limits<R>::epsilon();
        constexpr R step    = static_cast<R>(8) * epsilon * epsilon;

        fir_expansion<R, Order> out{};
        const response_pair<R>  cosine = detail::pair_halves(w.re.high);
        const response_pair<R>  sine   = detail::pair_halves(w.im.high);
        for (std::size_t i = count; i-- > 0;) {
            for (std::size_t k = Order; k-- > 0;) {
                const response_complex_pair<R> a = out.a[k];
                const response_complex_pair<R> b =
                    k > 0 ? out.a[k - 1]
                          : response_complex_pair<R>{detail::fir_tap_pair<R>(taps[i]), response_pair<R>{R{0}, R{0}}};
                const response_pair<R> x   = detail::pair_halves(a.re.high);
                const response_pair<R> y   = detail::pair_halves(a.im.high);
                const response_pair<R> xc  = detail::pair_product(a.re.high, x, w.re.high, cosine);
                const response_pair<R> ys  = detail::pair_product(a.im.high, y, w.im.high, sine);
                const response_pair<R> xs  = detail::pair_product(a.re.high, x, w.im.high, sine);
                const response_pair<R> yc  = detail::pair_product(a.im.high, y, w.re.high, cosine);
                const response_pair<R> re1 = detail::pair_sum(xc.high, -ys.high);
                const response_pair<R> re2 = detail::pair_sum(re1.high, b.re.high);
                const response_pair<R> im1 = detail::pair_sum(xs.high, yc.high);
                const response_pair<R> im2 = detail::pair_sum(im1.high, b.im.high);

                const R re_low = (a.re.low * w.re.high + a.re.high * w.re.low)
                                 - (a.im.low * w.im.high + a.im.high * w.im.low) + (xc.low - ys.low)
                                 + (re1.low + re2.low) + b.re.low;
                const R im_low = (a.re.low * w.im.high + a.re.high * w.im.low)
                                 + (a.im.low * w.re.high + a.im.high * w.re.low) + (xs.low + yc.low)
                                 + (im1.low + im2.low) + b.im.low;
                out.a[k] = {detail::pair_of(re2.high, re_low), detail::pair_of(im2.high, im_low)};
                out.bound[k] += (k > 0 ? out.bound[k - 1] : R{0}) + step * detail::pair_size(out.a[k]);
            }
        }
        return out;
    }

    /// |z / size|^2, which keeps its digits where |z|^2 would leave the type's range.
    template <typename R>
    constexpr R pair_power(const response_complex_pair<R>& z, R size) noexcept {
        const R x = z.re.high / size;
        const R y = z.im.high / size;
        return x * x + y * y;
    }

    /// What a zero of multiplicity `zeros` at w leaves for the delay, and how far that may be off.
    template <typename R>
    struct fir_delay_reading {
        R    delay;
        R    within;
        bool known; ///< false where the sum it divides by is lost in its own rounding
    };

    /// zeros / 2 + Re(w a_(zeros + 1) / a_zeros), its numerator in pairs, since the quotient beside a
    /// zero is far larger than its real part. Its bound has the two sums' own and, where a sum
    /// below is taken as 0 and is not, what that moves it by.
    template <typename R, std::size_t Order>
    constexpr fir_delay_reading<R> fir_delay_past(const fir_expansion<R, Order>& at, const response_complex_pair<R>& w,
                                                  std::size_t zeros) noexcept {
        const response_complex_pair<R>& a    = at.a[zeros];
        const response_complex_pair<R>& b    = at.a[zeros + 1];
        const R                         size = detail::pair_size(a);
        if (!(size > static_cast<R>(16) * at.bound[zeros])) {
            return {R{0}, R{0}, false};
        }
        const response_pair<R> re =
            detail::pair_add(detail::pair_multiply(w.re, b.re), detail::pair_minus(detail::pair_multiply(w.im, b.im)));
        const response_pair<R> im =
            detail::pair_add(detail::pair_multiply(w.re, b.im), detail::pair_multiply(w.im, b.re));
        const response_pair<R> dot = detail::pair_add(detail::pair_multiply(re, a.re), detail::pair_multiply(im, a.im));
        const R                turn = detail::pair_size(b) / size;
        const R below = zeros > 0 ? (detail::pair_size(at.a[zeros - 1]) + at.bound[zeros - 1]) / size : R{0};
        return {static_cast<R>(zeros) * static_cast<R>(0.5) + dot.high / size / (size * detail::pair_power(a, size)),
                R{2} * (at.bound[zeros + 1] / size + turn * (at.bound[zeros] / size) + turn * turn * below), true};
    }

    /// How many zeros stand together by w, past `zeros` of them already taken, as the sums have it:
    /// n zeros at one place make a_0 a_2 / a_1^2 of their own n-th power (n - 1) / (2 n), so 0, 1/4 and
    /// 1/3, and the thresholds are an eighth and 0.29, squared.
    template <typename R, std::size_t Order>
    constexpr std::size_t fir_zeros_more(const fir_expansion<R, Order>& at, std::size_t zeros) noexcept {
        const R size = detail::pair_size(at.a[zeros + 1]);
        if (!(size > R{0})) {
            return 1;
        }
        const R scale = static_cast<R>(zeros + 2) / static_cast<R>(2 * (zeros + 1)); // of derivatives over factorials
        const R under = detail::pair_power(at.a[zeros + 1], size);
        const R ratio = detail::pair_power(at.a[zeros], size) * detail::pair_power(at.a[zeros + 2], size)
                        / (under * under) * scale * scale;
        return ratio < static_cast<R>(0.015625) ? 1 : (ratio < static_cast<R>(0.085) ? 2 : 3);
    }

    /// The sum of `count` taps times e^(-j 2 pi f n), at a finite f, in the taps' own units.
    template <typename R, typename C>
    constexpr complex<R> fir_response_sum(const C* taps, std::size_t count, R f) noexcept {
        const fir_expansion<R, 1> at = detail::fir_expand<1>(taps, count, detail::fir_turn(f));
        return {at.a[0].re.high, at.a[0].im.high};
    }

    /// The sums out of line for what a plain quotient cannot answer: a zero on the circle, or nearly.
    template <typename R, typename C>
    CATENAE_NOINLINE constexpr R fir_delay_by_a_zero(const C* taps, std::size_t count,
                                                     const response_complex_pair<R>& w, R enough) noexcept {
        constexpr std::size_t     most = 3; // zeros together; more read as three
        const fir_expansion<R, 5> at   = detail::fir_expand<most + 2>(taps, count, w);
        for (std::size_t zeros = 0; zeros <= most; ++zeros) {
            const fir_delay_reading<R> plain = detail::fir_delay_past(at, w, zeros);
            if (!plain.known) {
                continue;
            }
            if (plain.within <= enough || zeros == most) {
                return plain.delay;
            }
            const std::size_t          past  = zeros + detail::fir_zeros_more(at, zeros);
            const fir_delay_reading<R> limit = detail::fir_delay_past(at, w, past < most ? past : most);
            return limit.known && detail::response_magnitude(plain.delay - limit.delay) <= plain.within ? limit.delay
                                                                                                        : plain.delay;
        }
        return R{0};
    }

    /// The group delay of `count` taps at a finite f, in frames.
    template <typename R, typename C>
    constexpr R fir_response_delay(const C* taps, std::size_t count, R f) noexcept {
        constexpr R enough = std::is_same<R, float>::value ? static_cast<R>(3e-4) : static_cast<R>(1.5e-8);

        const response_complex_pair<R> w     = detail::fir_turn(f);
        const fir_delay_reading<R>     plain = detail::fir_delay_past(detail::fir_expand<2>(taps, count, w), w, 0);
        if (plain.known && plain.within <= enough) {
            return plain.delay;
        }
        return detail::fir_delay_by_a_zero(taps, count, w, enough);
    }

} // namespace detail


CATENAE_END_NAMESPACE

#endif // CATENAE_DETAIL_FIR_RESPONSE_H
