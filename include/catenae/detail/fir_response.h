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
/// (Horner's shifted polynomial, Knuth, vol. 2, 4.6.4), with an estimate of each's rounding beside
/// it: every step rounds in its second word, and is taken to lose R's epsilon of that word. It is an
/// estimate and not a bound, which a reading beside a pair of zeros a hair apart has to have: a bound
/// over the first words is there thousands of times what the sums lose.
///
/// With a_m the m-th sum, m zeros on the circle at w leave m / 2 frames and Re(w a_(m+1) / a_m) of the
/// rest, and m of 0 is the plain quotient. Each m whose a_m is not lost in its rounding is a reading,
/// with how far off it may be: what its sums lost, and for m zeros what the sums below a_m move it by
/// where they are not 0. The plain quotient is the delay unless a reading that stands within what it
/// may be off is surer than it. So the limit is taken on a zero of the circle and beside one, where
/// the two agree and the quotient is coarse, and a zero beside the circle keeps its own delay.
///
/// Taps are read times a power of two that puts the largest near 1, so a product keeps its second word
/// and stays in range whatever the taps' size.
///
/// | Contract | |
/// |---------|----------------------------------------------------------------------------------------|
/// | Sum      | `fir_response_sum<R>(taps, count, f)`: P at a finite f, in the taps' own units         |
/// | Delay    | `fir_response_delay<R>(taps, count, f)`: in frames, of taps in `float`, `double` or an integer |
/// | Reader   | R, `float` or `double`; no maths library, no check, a constant expression              |
/// | Zeros    | up to seven together on the circle; on more the delay is not a number                 |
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
        const R     whole  = factor * a;
        const R     high   = whole - (whole - a);
        return {high, a - high};
    }

    /// a times b, exactly, from each and its halves.
    template <typename R>
    constexpr response_pair<R> pair_product(R a, response_pair<R> in_a, R b, response_pair<R> in_b) noexcept {
        const R product = a * b;
        return {product, ((in_a.high * in_b.high - product) + in_a.high * in_b.low + in_a.low * in_b.high)
                             + in_a.low * in_b.low};
    }

    /// a times a power of two, exactly.
    template <typename R>
    constexpr response_pair<R> pair_scaled(response_pair<R> a, R power) noexcept {
        return {a.high * power, a.low * power};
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

    /// A power of two that takes a magnitude above 0 to between 2^-16 and 2^16, as 1 does most taps.
    template <typename T>
    constexpr T fir_power_for(T magnitude) noexcept {
        constexpr T up    = static_cast<T>(65536);
        constexpr T down  = T{1} / up;
        constexpr T most  = down / std::numeric_limits<T>::min(); // whose own inverse is a normal number
        T           power = T{1};
        while (magnitude * power > up) {
            power *= down;
        }
        while (magnitude > T{0} && magnitude * power < down && power < most) {
            power *= up;
        }
        return power;
    }

    /// The power of two a table's taps are read times: 1 for an integer's.
    template <typename C>
    constexpr C fir_tap_power(const C* taps, std::size_t count) noexcept {
        if constexpr (std::is_integral<C>::value) {
            return C{1};
        }
        else {
            C largest = C{0};
            for (std::size_t i = 0; i < count; ++i) {
                const C size = detail::response_magnitude(taps[i]);
                largest      = size > largest ? size : largest;
            }
            return detail::fir_power_for(largest);
        }
    }

    /// A tap times `power` in a pair of R, whole: an integer of 32 bits and a double are more than a
    /// float holds.
    template <typename R, typename C>
    constexpr response_pair<R> fir_tap_pair(C tap, C power) noexcept {
        if constexpr (std::is_integral<C>::value) {
            const R high = static_cast<R>(tap);
            return {high, static_cast<R>(std::int64_t{tap} - static_cast<std::int64_t>(high))};
        }
        else {
            const C scaled = tap * power;
            const R high   = static_cast<R>(scaled);
            return {high, static_cast<R>(scaled - static_cast<C>(high))};
        }
    }

    /// P, P' / 1!, P'' / 2! and on at a point, and what the rounding is taken to have lost of each.
    template <typename R, std::size_t Order>
    struct fir_expansion {
        std::array<response_complex_pair<R>, Order> a{};
        std::array<R, Order>                        lost{};
    };

    /// The taps' polynomial, times `power`, expanded about w: each tap, last first, takes every sum
    /// times w, and adds to each what the one below it was and to the first the tap.
    template <std::size_t Order, typename R, typename C>
    constexpr fir_expansion<R, Order> fir_expand(const C* taps, std::size_t count, C power,
                                                 const response_complex_pair<R>& w) noexcept {
        fir_expansion<R, Order> out{};
        const response_pair<R>  cosine = detail::pair_halves(w.re.high);
        const response_pair<R>  sine   = detail::pair_halves(w.im.high);
        for (std::size_t i = count; i-- > 0;) {
            for (std::size_t k = Order; k-- > 0;) {
                const response_complex_pair<R> a = out.a[k];
                const response_complex_pair<R> b =
                    k > 0 ? out.a[k - 1]
                          : response_complex_pair<R>{detail::fir_tap_pair<R>(taps[i], power),
                                                     response_pair<R>{R{0}, R{0}}};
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
                out.lost[k] += (k > 0 ? out.lost[k - 1] : R{0})
                               + std::numeric_limits<R>::epsilon()
                                     * (detail::response_magnitude(re_low) + detail::response_magnitude(im_low));
            }
        }
        return out;
    }

    /// A delay, and how far off it may be.
    template <typename R>
    struct fir_delay_reading {
        R    delay;
        R    within;
        bool known; ///< false where the sum it divides by is lost in its own rounding
    };

    /// zeros / 2 + Re(w a_(zeros + 1) / a_zeros), its numerator in pairs, since the quotient beside a
    /// zero is far larger than its real part. It may be off by what the two sums lost, by what the
    /// sum below moves it by where it is not 0, and by w's own place: off DC, Nyquist and a quarter w is on
    /// the circle to about R's epsilon squared. What a sum lost is an estimate, so one under 64 times it is
    /// taken as lost: at 16, a few taps beside three zeros had a sum of roundings read as their own.
    template <typename R, std::size_t Order>
    constexpr fir_delay_reading<R> fir_delay_past(const fir_expansion<R, Order>& at, const response_complex_pair<R>& w,
                                                  std::size_t zeros) noexcept {
        const R size = detail::pair_size(at.a[zeros]);
        if (!(size > static_cast<R>(64) * at.lost[zeros])) {
            return {R{0}, R{0}, false};
        }
        const R                        power = detail::fir_power_for(size); // so that no product leaves the range
        const response_complex_pair<R> a     = {detail::pair_scaled(at.a[zeros].re, power),
                                                detail::pair_scaled(at.a[zeros].im, power)};
        const response_complex_pair<R> b     = {detail::pair_scaled(at.a[zeros + 1].re, power),
                                                detail::pair_scaled(at.a[zeros + 1].im, power)};
        const response_pair<R>         re =
            detail::pair_add(detail::pair_multiply(w.re, b.re), detail::pair_minus(detail::pair_multiply(w.im, b.im)));
        const response_pair<R> im =
            detail::pair_add(detail::pair_multiply(w.re, b.im), detail::pair_multiply(w.im, b.re));
        const response_pair<R> dot = detail::pair_add(detail::pair_multiply(re, a.re), detail::pair_multiply(im, a.im));

        const R    turn  = detail::pair_size(at.a[zeros + 1]) / size;
        const R    below = zeros > 0 ? detail::pair_size(at.a[zeros - 1]) / size : R{0};
        const bool exact = detail::response_is_zero(w.re.low) && detail::response_is_zero(w.im.low);
        const R    place = exact ? R{0} : std::numeric_limits<R>::epsilon() * std::numeric_limits<R>::epsilon();
        return {
            static_cast<R>(zeros) * static_cast<R>(0.5) + dot.high / (a.re.high * a.re.high + a.im.high * a.im.high),
            R{4} * (at.lost[zeros + 1] / size + turn * (at.lost[zeros] / size)) + R{2} * turn * turn * (below + place),
            true};
    }

    /// The sum of `count` taps times e^(-j 2 pi f n), at a finite f, in the taps' own units.
    template <typename R, typename C>
    constexpr complex<R> fir_response_sum(const C* taps, std::size_t count, R f) noexcept {
        using common                    = std::common_type_t<R, C>;
        const C                   power = detail::fir_tap_power(taps, count);
        const common              back  = common{1} / static_cast<common>(power);
        const fir_expansion<R, 1> at    = detail::fir_expand<1>(taps, count, power, detail::fir_turn(f));
        return {static_cast<R>(static_cast<common>(at.a[0].re.high) * back),
                static_cast<R>(static_cast<common>(at.a[0].im.high) * back)};
    }

    /// The sums out of line for what a plain quotient may not answer: a zero on the circle, or nearly.
    template <typename R, typename C>
    CATENAE_NOINLINE constexpr R fir_delay_by_a_zero(const C* taps, std::size_t count, C power,
                                                     const response_complex_pair<R>& w) noexcept {
        constexpr std::size_t            most = 7; // zeros together
        const fir_expansion<R, most + 2> at   = detail::fir_expand<most + 2>(taps, count, power, w);
        fir_delay_reading<R>             best = {std::numeric_limits<R>::quiet_NaN(), R{0}, false};
        for (std::size_t zeros = 0; zeros <= most; ++zeros) {
            const fir_delay_reading<R> next = detail::fir_delay_past(at, w, zeros);
            const bool                 surer =
                next.within < best.within && detail::response_magnitude(next.delay - best.delay) <= best.within;
            if (next.known && (!best.known || surer)) {
                best = next;
            }
        }
        return best.delay;
    }

    /// The group delay of `count` taps at a finite f, in frames.
    template <typename R, typename C>
    constexpr R fir_response_delay(const C* taps, std::size_t count, R f) noexcept {
        constexpr R enough = std::is_same<R, float>::value ? static_cast<R>(3e-4) : static_cast<R>(1.5e-8);

        const C                        power = detail::fir_tap_power(taps, count);
        const response_complex_pair<R> w     = detail::fir_turn(f);
        const fir_delay_reading<R> plain = detail::fir_delay_past(detail::fir_expand<2>(taps, count, power, w), w, 0);
        if (plain.known && plain.within <= enough) {
            return plain.delay;
        }
        return detail::fir_delay_by_a_zero(taps, count, power, w);
    }

} // namespace detail


CATENAE_END_NAMESPACE

#endif // CATENAE_DETAIL_FIR_RESPONSE_H
