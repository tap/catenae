/// @file log_domain.h
/// @brief The integer log domain of fixed-point levels and gains: log2 and exp2 in bits held as Q7.24.
///
/// A level is held in bits, the log2 of an amplitude, as Q7.24 in an int32: +-128 bits (+-770.6 dB)
/// in steps of 2^-24 bit (0.36 micro-dB), one bit `one_q7_24`; a gain is Q4.27, unity `one_q4_27`.
/// `log2_q7_24(v)`, of an unsigned 32-bit v >= 1, takes its whole part from v's leading zeros
/// (`leading_zeros`); the 31 bits below the leading one are f in Q0.32, and
/// log2(1 + f) = f q(f), q of degree 8 by Horner in Q2.30, each product floored, with one rounding,
/// half up, to Q7.24, so a power of two's log2 is exact. `exp2_q4_27(e)`, of e in Q7.24 below 4 bits,
/// takes floor(e) as a shift and 2^f = 1 + f r(f) for its fraction, r of degree 5 by Horner in
/// Q2.30, and rounds the mantissa once, half up, to Q4.27; below 2^-28 it is 0, and 2^0 is 1
/// exactly. `exp2_q31(e)`, of any e in Q7.24, is the same 2^e rounded once, half up, to q31 for e
/// below 0: a frequency of octaves below Nyquist, 1 at 31 and 32 octaves below, 0 below that, and
/// q31's largest word at and above 0. `apply_q4_27(x, g)` multiplies a sample by a Q4.27 gain: a
/// 64-bit product, rounded once, half up, by 27 bits and saturated, so at unity it is the sample,
/// bit for bit. Each polynomial interpolates its function at the Chebyshev points on [0, 1]
/// (Trefethen, "Approximation Theory and Approximation Practice", SIAM, 2013), and `tools/tablegen`
/// writes them into `log_domain_tables.h`. It is integers only, 32 x 32 to 64-bit products and
/// shifts, with no FPU and no libm. Of its caller it asks v >= 1 and e below 4 bits: a v of 0,
/// which has no leading one, reads as v = 1 does, and an e of 4 bits or more is an audit check.
///
/// | Contract    |                                                                                         |
/// |-------------|-----------------------------------------------------------------------------------------|
/// | Domain      | bits, the log2 of an amplitude, as Q7.24 in an int32: +-128 bits (+-770.6 dB)           |
/// | Ones        | `one_q7_24`, one bit of level, and `one_q4_27`, a gain of 1; `leading_zeros(v)`, v >= 1 |
/// | log2        | `log2_q7_24(v)`, v >= 1 in 32 bits, to Q7.24; a power of two's is exact                 |
/// | exp2        | `exp2_q4_27(e)`, e in Q7.24 below 4 bits, to Q4.27; 0 below 2^-28, and 2^0 is 1 exactly |
/// | exp2 to q31 | `exp2_q31(e)`, any e in Q7.24, to q31; 0 below -32, the largest word at and above 0    |
/// | Apply       | `apply_q4_27(x, g)`: one rounding, half up, saturated; at unity the sample, bit for bit |
/// | Polynomials | `log_domain_tables.h`, which `tools/tablegen` writes                                    |
/// | Accuracy    | log2 within 1.01 of Q7.24's last bit; exp2 within half of Q4.27's and 7e-9 of its value |
/// | Outside it  | v = 0 reads as v = 1; an e of 4 bits or more is an audit check; samples to 32 bits      |
/// | Arithmetic  | integers only: 32 x 32 to 64-bit products and shifts, no FPU, no libm                   |
///
/// Its requirements, @reqref{CAT-LOG-DOMAIN-001} to @reqref{CAT-LOG-DOMAIN-008}, are in
/// `requirements/log_domain.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_LOG_DOMAIN_H
#define CATENAE_LOG_DOMAIN_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>

#include "catenae/check.h"
#include "catenae/detail/log_domain_tables.h"
#include "catenae/namespace.h"
#include "catenae/narrow.h"
#include "catenae/shift.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// Q7.24: the log domain's fraction bits.
    inline constexpr int k_log_frac_bits = 24;

    /// Q4.27: a gain's fraction bits.
    inline constexpr int k_gain_frac_bits = 27;

    /// A polynomial at f in Q0.32, its coefficients in Q2.30, c[0] first, by Horner, each
    /// product floored: the value in Q2.30.
    template <std::size_t N>
    constexpr std::int32_t horner_q2_30(const std::array<std::int32_t, N>& c, std::int64_t f) noexcept {
        std::int32_t acc = c[N - 1];
        for (std::size_t i = N - 1; i-- > 0;) {
            acc = c[i] + narrow<std::int32_t>(shift_right(static_cast<std::int64_t>(acc) * f, 32));
        }
        return acc;
    }

} // namespace detail


/// One bit, 6.02 dB, in Q7.24.
inline constexpr std::int32_t one_q7_24 = shift_left(std::int32_t{1}, detail::k_log_frac_bits);

/// Unity, a gain of 1, in Q4.27.
inline constexpr std::int32_t one_q4_27 = shift_left(std::int32_t{1}, detail::k_gain_frac_bits);


/// The leading zeros of v: a binary search, five steps. At v = 0 it is 31, as at v = 1.
constexpr int leading_zeros(std::uint32_t v) noexcept {
    int n = 0;
    if (v <= 0x0000FFFFu) {
        n += 16;
        v <<= 16u;
    }
    if (v <= 0x00FFFFFFu) {
        n += 8;
        v <<= 8u;
    }
    if (v <= 0x0FFFFFFFu) {
        n += 4;
        v <<= 4u;
    }
    if (v <= 0x3FFFFFFFu) {
        n += 2;
        v <<= 2u;
    }
    if (v <= 0x7FFFFFFFu) {
        n += 1;
    }
    return n;
}


/// log2(v) in Q7.24, for v >= 1; at v = 0 it is 0, as at v = 1.
constexpr std::int32_t log2_q7_24(std::uint32_t v) noexcept {
    const int           z = leading_zeros(v);
    const std::uint32_t m = v << static_cast<unsigned>(z); // the leading one at bit 31
    // The 31 bits below the leading one, as a fraction in Q0.32.
    const std::uint32_t below = m << 1u; // the leading one shifted out
    const auto          f     = static_cast<std::int64_t>(below);
    const std::int32_t  q     = detail::horner_q2_30(detail::k_log2_quotient, f);
    const std::int64_t  frac  = shift_right(static_cast<std::int64_t>(q) * f, 32); // Q2.30, [0, 1]
    return shift_left(31 - z, detail::k_log_frac_bits)
           + narrow<std::int32_t>(shift_right(frac + shift_left(std::int64_t{1}, 5), 6));
}


/// 2^e in Q4.27, for e in Q7.24 below 4 bits, which the audit level checks; 0 below 2^-28.
constexpr std::int32_t exp2_q4_27(std::int32_t e) noexcept {
    check_audit(e < 4 * one_q7_24, check::invariant);
    const std::int32_t n = shift_right(e, detail::k_log_frac_bits); // floor(e)
    // The fraction, in Q0.32.
    const std::int64_t f    = static_cast<std::int64_t>(e - shift_left(n, detail::k_log_frac_bits)) * 256;
    const std::int32_t r    = detail::horner_q2_30(detail::k_exp2_quotient, f);
    const std::int64_t mant = shift_left(std::int64_t{1}, 30) + shift_right(static_cast<std::int64_t>(r) * f, 32);
    // 2^e = mant 2^(n - 30), in Q4.27 mant 2^(n - 3): a shift right of 3 - n.
    const int s = 3 - n;
    if (s > 31) {
        return 0;
    }
    if (s == 0) {
        return narrow<std::int32_t>(mant);
    }
    return narrow<std::int32_t>(shift_right(mant + shift_left(std::int64_t{1}, s - 1), s));
}


/// 2^e in q31, for any e in Q7.24: the largest word at and above 0, 0 below -32.
constexpr std::int32_t exp2_q31(std::int32_t e) noexcept {
    if (e >= 0) {
        return std::numeric_limits<std::int32_t>::max();
    }
    const std::int32_t n = shift_right(e, detail::k_log_frac_bits); // floor(e), -128 to -1
    // The fraction, in Q0.32.
    const std::int64_t f    = static_cast<std::int64_t>(e - shift_left(n, detail::k_log_frac_bits)) * 256;
    const std::int32_t r    = detail::horner_q2_30(detail::k_exp2_quotient, f);
    const std::int64_t mant = shift_left(std::int64_t{1}, 30) + shift_right(static_cast<std::int64_t>(r) * f, 32);
    // 2^e = mant 2^(n - 30), in q31 mant 2^(n + 1): a shift right of -1 - n.
    const int s = -1 - n;
    if (s > 31) {
        return 0;
    }
    if (s == 0) {
        // n = -1: mant is below 2^31, so the word is in range.
        return narrow<std::int32_t>(mant);
    }
    return narrow<std::int32_t>(shift_right(mant + shift_left(std::int64_t{1}, s - 1), s));
}


/// x times a Q4.27 gain, rounded once half up and saturated to T, a signed sample of 32 bits at most.
template <typename T>
constexpr T apply_q4_27(T x, std::int32_t g) noexcept {
    static_assert(std::is_integral<T>::value && std::is_signed<T>::value && sizeof(T) <= sizeof(std::int32_t),
                  "catenae: apply_q4_27 takes a signed integer sample of 32 bits at most");
    constexpr auto     lo = static_cast<std::int64_t>(std::numeric_limits<T>::min());
    constexpr auto     hi = static_cast<std::int64_t>(std::numeric_limits<T>::max());
    const std::int64_t p  = static_cast<std::int64_t>(x) * g;
    const std::int64_t v =
        shift_right(p + shift_left(std::int64_t{1}, detail::k_gain_frac_bits - 1), detail::k_gain_frac_bits);
    return narrow<T>(v < lo ? lo : (v > hi ? hi : v));
}


CATENAE_END_NAMESPACE

#endif // CATENAE_LOG_DOMAIN_H
