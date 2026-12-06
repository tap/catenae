/// @file iir_allpass.h
/// @brief The allpass sections the recursive stages by 2 and by 3 run, in each format, and the
/// paths that chain them: DspTap's arithmetic, over state the stage owns.
///
/// A first-order section is (a + w^-1) / (1 + a w^-1), run as y = x1 + a (x - y1); a second-order
/// one is (c2 + c1 w^-1 + w^-2) / (1 + c1 w^-1 + c2 w^-2), run as y = c2 (x - y2) + c1 (x1 - y1) +
/// x2. A path's sections share their joints, so n sections hold n + 1. In float and double the
/// states, coefficients and products are in S and the expressions run as written, float's states
/// in float (DspTap's I14), and the mean of three is the sum times S's 1/3. A fixed state keeps g
/// integer bits above full scale, the template's second argument: two for the stage by 2, three
/// for the stage by 3. A section's arithmetic does not read g; the input, the output and the means
/// do. In Q15 the states are int32 in Q2.29 or Q3.28 and the input is taken as x 2^(16 - g),
/// first-order coefficients Q0.31 and second-order ones Q2.30; every product and sum is in 64 bits,
/// the difference nodes formed there and never stored, with floor truncation at a first-order
/// section's output and magnitude truncation at a second-order one's. In Q31 the states are int64
/// in Q2.60 or Q3.59 and the input is taken as x 2^(31 - g), the products exact in 96 bits, with
/// the same truncations. The output leaves the state once, rounded half up and saturated, the only
/// saturation: a path's >> (16 - g) (Q15) or >> (31 - g) (Q31), the two-path half-sum's one more.
/// The three-path mean is exact: round half up of the sum over 3 2^k, k the path's shift, as
/// floor(floor((sum + 3 2^(k - 1)) / 2^k) / 3), the division a multiply by 0x55555556 (3 times it
/// is 2^32 + 2, exact below 2^31). Sums run in unsigned arithmetic and are read back by
/// `twos_complement`, and every shift of a signed value is `shift_right`, so a state past its word
/// wraps, defined on every compiler. The arithmetic is DspTap's `iir_kernels.h` at 4b30a02
/// (NOTICE.md): `iir_traits`, `allpass1_path`, `allpass2_path` and the mean of two, bit for bit at
/// two guard bits; the rounding choices are Jackson's (1969, 1970). The guard-bit count and the
/// mean of three are catenae's own.
///
/// | Contract   |                                                                                                     |
/// |------------|-----------------------------------------------------------------------------------------------------|
/// | Sections   | first order y = x1 + a (x - y1); second order y = c2 (x - y2) + c1 (x1 - y1) + x2; joints shared    |
/// | Floating   | states, coefficients and products in S, as written; the mean of three is the sum times S's 1/3      |
/// | Guard bits | g integer bits above full scale in a fixed state: two for the stage by 2, three for the stage by 3  |
/// | Q15        | states int32 in Q2.29 or Q3.28, input x 2^(16 - g); coefficients Q0.31 and Q2.30; sums in 64 bits   |
/// | Q31        | states int64 in Q2.60 or Q3.59, input x 2^(31 - g); products exact in 96 bits; the same truncations |
/// | Truncation | floor at a first-order section's output, magnitude at a second-order one's                          |
/// | Output     | leaves the state once, rounded half up and saturated: the only saturation                           |
/// | Mean of 3  | exact: round half up of the sum over 3 2^k, saturated; the division a multiply by 0x55555556        |
/// | Defined    | sums unsigned, words read by `twos_complement`, every signed shift `shift_right` (DEV-007)          |
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_DETAIL_IIR_ALLPASS_H
#define CATENAE_DETAIL_IIR_ALLPASS_H

#include <cstddef>
#include <cstdint>
#include <limits>

#include "catenae/detail/iir_fixed.h"
#include "catenae/detail/shift.h"
#include "catenae/namespace.h"
#include "catenae/sample_traits.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// The section arithmetic of a storage type, a fixed one's states with `Guard` integer bits
    /// above full scale (2 or 3). The state's type, the coefficients and the sections are the
    /// same at either count, so a path is written over the storage type alone.
    template <typename V, int Guard = 2>
    struct allpass_arithmetic;

    /// The floating formats: everything in F.
    template <typename F>
    struct floating_allpass {
        using state  = F; ///< a joint's value
        using coeff1 = F; ///< a first-order coefficient
        using coeff2 = F; ///< a second-order coefficient

        static constexpr coeff1 make_coeff1(double a) noexcept {
            return static_cast<F>(a);
        }

        static constexpr coeff2 make_coeff2(double c) noexcept {
            return static_cast<F>(c);
        }

        static constexpr state input(F x) noexcept {
            return x;
        }

        static constexpr F output(state y) noexcept {
            return y;
        }

        static constexpr F output_mean2(state a, state b) noexcept {
            return static_cast<F>(0.5) * (a + b);
        }

        /// (a + b + c) times F's 1/3: the three-path stage's mean.
        static constexpr F output_mean3(state a, state b, state c) noexcept {
            return (a + b + c) * static_cast<F>(1.0 / 3.0);
        }

        /// y = x1 + a (x - y1).
        static constexpr state allpass1(state x, state x1, state y1, coeff1 a) noexcept {
            return x1 + a * (x - y1);
        }

        /// y = c2 (x - y2) + c1 (x1 - y1) + x2.
        static constexpr state allpass2(state x, state x1, state x2, state y1, state y2, coeff2 c1,
                                        coeff2 c2) noexcept {
            return c2 * (x - y2) + c1 * (x1 - y1) + x2;
        }
    };

    template <int Guard>
    struct allpass_arithmetic<float, Guard> : floating_allpass<float> {};

    template <int Guard>
    struct allpass_arithmetic<double, Guard> : floating_allpass<double> {};

    /// x - y modulo 2^64: the difference node, exact whenever it fits.
    constexpr std::int64_t wrapping_difference(std::int64_t x, std::int64_t y) noexcept {
        return twos_complement<std::int64_t>(static_cast<std::uint64_t>(x) - static_cast<std::uint64_t>(y));
    }

    /// floor(u / 3) for 0 <= u < 2^31: the high word of u times 0x55555556. Three times that is
    /// 2^32 + 2, so the product over 2^32 is u / 3 + 2 u / (3 2^32), and the second term, below
    /// 1/3, cannot carry a remainder of at most 2/3 to the next integer.
    constexpr std::int32_t third_of(std::int32_t u) noexcept {
        return static_cast<std::int32_t>(shift_right(static_cast<std::int64_t>(u) * std::int64_t{0x55555556}, 32));
    }

    /// Q15: int32 states in Q2.29 or Q3.28, Q0.31 and Q2.30 coefficients, 64-bit products and sums.
    template <int Guard>
    struct allpass_arithmetic<std::int16_t, Guard> {
        static_assert(Guard == 2 || Guard == 3, "catenae: a fixed allpass state keeps two or three guard bits");
        using state  = std::int32_t; ///< Q2.29 or Q3.28: `Guard` integer guard bits
        using coeff1 = std::int32_t; ///< Q0.31
        using coeff2 = std::int32_t; ///< Q2.30

        static constexpr int k_shift = 16 - Guard; ///< Q0.15 to the state: 14 or 13

        static constexpr coeff1 make_coeff1(double a) noexcept {
            return round_sat<std::int32_t>(a * 2147483648.0); // 2^31
        }

        static constexpr coeff2 make_coeff2(double c) noexcept {
            return round_sat<std::int32_t>(c * 1073741824.0); // 2^30
        }

        static constexpr state input(std::int16_t x) noexcept {
            return shift_left(static_cast<std::int32_t>(x), k_shift);
        }

        /// A value in Q0.15's units to the format, saturating.
        static constexpr std::int16_t saturated(std::int64_t r) noexcept {
            return r > 32767 ? std::int16_t{32767} : (r < -32768 ? std::int16_t{-32768} : static_cast<std::int16_t>(r));
        }

        /// The state to Q0.15, round half up, saturating.
        static constexpr std::int16_t output(state y) noexcept {
            return saturated(
                shift_right(static_cast<std::int64_t>(y) + shift_left(std::int64_t{1}, k_shift - 1), k_shift));
        }

        /// (a + b) / 2 to Q0.15, round half up, saturating.
        static constexpr std::int16_t output_mean2(state a, state b) noexcept {
            const std::int64_t s = static_cast<std::int64_t>(a) + b;
            return saturated(shift_right(s + shift_left(std::int64_t{1}, k_shift), k_shift + 1));
        }

        /// (a + b + c) / 3 to Q0.15, exactly round half up, saturating: t = floor((a + b + c +
        /// 3 2^(k - 1)) / 2^k) in 64 bits, within 3 2^18 + 1 of zero, then floor(t / 3) on t + 3 2^19.
        static constexpr std::int16_t output_mean3(state a, state b, state c) noexcept {
            const std::int64_t s = static_cast<std::int64_t>(a) + b + c + 3 * shift_left(std::int64_t{1}, k_shift - 1);
            const auto         t = static_cast<std::int32_t>(shift_right(s, k_shift));
            const std::int32_t lift = shift_left(std::int32_t{1}, 19);
            return saturated(std::int64_t{third_of(t + 3 * lift)} - lift);
        }

        /// y = x1 + floor(a (x - y1) / 2^31): the difference in 64 bits, the product below 2^63.
        static constexpr state allpass1(state x, state x1, state y1, coeff1 a) noexcept {
            const std::int64_t p = static_cast<std::int64_t>(a) * (static_cast<std::int64_t>(x) - y1);
            return low_word(static_cast<std::int64_t>(x1) + shift_right(p, 31));
        }

        /// y = trunc((x2 2^30 + c2 (x - y2) + c1 (x1 - y1)) / 2^30), toward zero.
        static constexpr state allpass2(state x, state x1, state x2, state y1, state y2, coeff2 c1,
                                        coeff2 c2) noexcept {
            std::uint64_t full = static_cast<std::uint64_t>(shift_left(static_cast<std::int64_t>(x2), 30));
            full += static_cast<std::uint64_t>(static_cast<std::int64_t>(c2) * (static_cast<std::int64_t>(x) - y2));
            full += static_cast<std::uint64_t>(static_cast<std::int64_t>(c1) * (static_cast<std::int64_t>(x1) - y1));
            return low_word(shift_toward_zero(twos_complement<std::int64_t>(full), 30));
        }
    };

    /// Q31: int64 states in Q2.60 or Q3.59, Q0.31 and Q2.30 coefficients, exact 96-bit products.
    template <int Guard>
    struct allpass_arithmetic<std::int32_t, Guard> {
        static_assert(Guard == 2 || Guard == 3, "catenae: a fixed allpass state keeps two or three guard bits");
        using state  = std::int64_t; ///< Q2.60 or Q3.59: `Guard` integer guard bits, the top bit the difference's
        using coeff1 = std::int32_t; ///< Q0.31
        using coeff2 = std::int32_t; ///< Q2.30

        static constexpr int k_shift = 31 - Guard; ///< Q0.31 to the state: 29 or 28

        static constexpr coeff1 make_coeff1(double a) noexcept {
            return round_sat<std::int32_t>(a * 2147483648.0); // 2^31
        }

        static constexpr coeff2 make_coeff2(double c) noexcept {
            return round_sat<std::int32_t>(c * 1073741824.0); // 2^30
        }

        static constexpr state input(std::int32_t x) noexcept {
            return shift_left(static_cast<std::int64_t>(x), k_shift);
        }

        /// A value in Q0.31's units to the format, saturating.
        static constexpr std::int32_t saturated(std::int64_t r) noexcept {
            return r > std::numeric_limits<std::int32_t>::max()
                       ? std::numeric_limits<std::int32_t>::max()
                       : (r < std::numeric_limits<std::int32_t>::min() ? std::numeric_limits<std::int32_t>::min()
                                                                       : static_cast<std::int32_t>(r));
        }

        /// The state to Q0.31, round half up, saturating: floor((y + 2^(k - 1)) / 2^k), taken as
        /// floor((floor(y / 2^(k - 1)) + 1) / 2) so that no sum can overflow.
        static constexpr std::int32_t output(state y) noexcept {
            return saturated(shift_right(shift_right(y, k_shift - 1) + 1, 1));
        }

        /// (a + b) / 2 to Q0.31, round half up, saturating: the sum taken as 2 (a / 2 + b / 2)
        /// floored plus the low bits, so it never overflows.
        static constexpr std::int32_t output_mean2(state a, state b) noexcept {
            const std::int64_t high = shift_right(a, 1) + shift_right(b, 1);
            const auto         low =
                static_cast<std::int64_t>((static_cast<std::uint64_t>(a) & 1u) + (static_cast<std::uint64_t>(b) & 1u));
            return saturated(
                shift_right(high + shift_left(std::int64_t{1}, k_shift - 1) + shift_right(low, 1), k_shift));
        }

        /// (a + b + c) / 3 to Q0.31, exactly round half up, saturating. Three states do not fit one
        /// sum, so each is split at bit k: t = floor((a + b + c + 3 2^(k - 1)) / 2^k) is the high
        /// parts' sum and the low parts' carry, below 2^38. floor(t / 3) saturates exactly when t
        /// is outside [-3 2^31, 3 2^31), so t is judged first; then t = 16 q + r gives floor(t / 3)
        /// = 5 q + floor((q + r) / 3), every term in 32 bits.
        static constexpr std::int32_t output_mean3(state a, state b, state c) noexcept {
            const std::uint64_t mask = (std::uint64_t{1} << static_cast<unsigned>(k_shift)) - 1u;
            const std::uint64_t low  = (static_cast<std::uint64_t>(a) & mask) + (static_cast<std::uint64_t>(b) & mask)
                                      + (static_cast<std::uint64_t>(c) & mask)
                                      + 3u * (std::uint64_t{1} << static_cast<unsigned>(k_shift - 1));
            const std::int64_t t = shift_right(a, k_shift) + shift_right(b, k_shift) + shift_right(c, k_shift)
                                   + static_cast<std::int64_t>(low >> static_cast<unsigned>(k_shift));
            const std::int64_t top = 3 * shift_left(std::int64_t{1}, 31);
            if (t >= top) {
                return std::numeric_limits<std::int32_t>::max();
            }
            if (t < -top) {
                return std::numeric_limits<std::int32_t>::min();
            }
            const auto         q    = static_cast<std::int32_t>(shift_right(t, 4)); // in [-3 2^27, 3 2^27)
            const auto         r    = static_cast<std::int32_t>(static_cast<std::uint64_t>(t) & 15u);
            const std::int32_t lift = shift_left(std::int32_t{1}, 27);
            return 5 * q - lift + third_of(q + r + 3 * lift);
        }

        /// floor(a d / 2^31) for an int32 a and an int64 d, exactly, modulo 2^64.
        static constexpr std::int64_t mul_q31_floor(std::int32_t a, std::int64_t d) noexcept {
            const std::int64_t dh = shift_right(d, 32);
            const auto         dl = static_cast<std::int64_t>(static_cast<std::uint64_t>(d) & 0xffffffffu);
            const std::int64_t ph = static_cast<std::int64_t>(a) * dh; // |.| < 2^62
            const std::int64_t pl = static_cast<std::int64_t>(a) * dl; // |.| < 2^63
            // a d = ph 2^32 + pl, so a d / 2^31 = 2 ph + pl / 2^31.
            return twos_complement<std::int64_t>((static_cast<std::uint64_t>(ph) << 1u)
                                                 + static_cast<std::uint64_t>(shift_right(pl, 31)));
        }

        /// y = x1 + floor(a (x - y1) / 2^31), the product exact.
        static constexpr state allpass1(state x, state x1, state y1, coeff1 a) noexcept {
            return twos_complement<std::int64_t>(
                static_cast<std::uint64_t>(x1)
                + static_cast<std::uint64_t>(mul_q31_floor(a, wrapping_difference(x, y1))));
        }

        /// y = trunc((x2 2^30 + c2 (x - y2) + c1 (x1 - y1)) / 2^30), exact, toward zero.
        static constexpr state allpass2(state x, state x1, state x2, state y1, state y2, coeff2 c1,
                                        coeff2 c2) noexcept {
            wide_accumulator acc{0u, 0u};
            acc.add_shifted30(x2);
            acc.mac(c2, wrapping_difference(x, y2));
            acc.mac(c1, wrapping_difference(x1, y1));
            return acc.toward_zero(30);
        }
    };

    /// y = A(x) through n first-order sections; `s` holds the n + 1 joints one path sample
    /// ago, section i's input at s[i] and its output at s[i + 1].
    template <typename V>
    inline typename allpass_arithmetic<V>::state allpass1_path(const typename allpass_arithmetic<V>::coeff1* a,
                                                               std::size_t n, typename allpass_arithmetic<V>::state* s,
                                                               typename allpass_arithmetic<V>::state x) noexcept {
        using arith = allpass_arithmetic<V>;
        for (std::size_t i = 0; i < n; ++i) {
            const typename arith::state y = arith::allpass1(x, s[i], s[i + 1], a[i]);
            s[i]                          = x;
            x                             = y;
        }
        s[n] = x;
        return x;
    }

    /// y = A1(x) through n2 second-order sections, (c[2i], c[2i + 1]) = (c1, c2), then n1 (0
    /// or 1) first-order ones; `s1` and `s2` hold the n2 + n1 + 1 joints one and two path
    /// samples ago.
    template <typename V>
    inline typename allpass_arithmetic<V>::state
    allpass2_path(const typename allpass_arithmetic<V>::coeff2* c, std::size_t n2,
                  const typename allpass_arithmetic<V>::coeff1* a, std::size_t n1,
                  typename allpass_arithmetic<V>::state* s1, typename allpass_arithmetic<V>::state* s2,
                  typename allpass_arithmetic<V>::state x) noexcept {
        using arith = allpass_arithmetic<V>;
        for (std::size_t i = 0; i < n2; ++i) {
            const typename arith::state y =
                arith::allpass2(x, s1[i], s2[i], s1[i + 1], s2[i + 1], c[2 * i], c[2 * i + 1]);
            s2[i] = s1[i];
            s1[i] = x;
            x     = y;
        }
        if (n1 != 0) {
            const typename arith::state y = arith::allpass1(x, s1[n2], s1[n2 + 1], a[0]);
            s2[n2]                        = s1[n2];
            s1[n2]                        = x;
            x                             = y;
        }
        s2[n2 + n1] = s1[n2 + n1];
        s1[n2 + n1] = x;
        return x;
    }

} // namespace detail


CATENAE_END_NAMESPACE

#endif // CATENAE_DETAIL_IIR_ALLPASS_H
