/// @file iir_allpass.h
/// @brief The allpass sections the recursive half-bands run, in each format, and the paths that
/// chain them: DspTap's arithmetic, over state the stage owns.
///
/// | Contract   |                                                                              |
/// |------------|------------------------------------------------------------------------------|
/// | Sections   | first order (a + w^-1) / (1 + a w^-1): y = x1 + a (x - y1); second order     |
/// |            | (c2 + c1 w^-1 + w^-2) / (1 + c1 w^-1 + c2 w^-2): y = c2 (x - y2) + c1 (x1 -   |
/// |            | y1) + x2. A path's sections share their joints: n sections hold n + 1        |
/// | Floating   | states, coefficients and products in S, the expressions as written (float's |
/// |            | states in float: DspTap's I14)                                               |
/// | Q15        | states int32 in Q2.29, the input x 2^14; first-order coefficients Q0.31,    |
/// |            | second-order Q2.30; every product and sum in 64 bits, the difference nodes  |
/// |            | formed there and never stored; floor truncation at a first-order section's  |
/// |            | output, magnitude truncation at a second-order one's                         |
/// | Q31        | states int64 in Q2.60, the input x 2^29; the products exact in 96 bits, the |
/// |            | same truncations                                                              |
/// | Output     | leaves the state once, round half up, saturating: a path's >> 14 (Q15) or   |
/// |            | >> 29 (Q31), the two-path half-sum's >> 15 or >> 30; the only saturation    |
/// | Defined    | sums run in unsigned arithmetic and are read back by `twos_complement`, and |
/// |            | every shift of a signed value is `shift_right` (DEV-007): a state past its   |
/// |            | word wraps, defined on every compiler                                         |
/// | Method     | DspTap's `iir_kernels.h` at 4b30a02 (NOTICE.md): `iir_traits`,               |
/// |            | `allpass1_path`, `allpass2_path` and the output means, their arithmetic bit  |
/// |            | for bit; the rounding choices are Jackson's (1969, 1970)                     |
// Copyright 2026 Timothy Place and the catenae contributors
#ifndef CATENAE_DETAIL_IIR_ALLPASS_H
#define CATENAE_DETAIL_IIR_ALLPASS_H

#include <cstddef>
#include <cstdint>
#include <limits>

#include "catenae/detail/abi.h"
#include "catenae/detail/iir_fixed.h"
#include "catenae/detail/shift.h"
#include "catenae/sample_traits.h"

namespace catenae {
    inline namespace CATENAE_ABI {
        namespace detail {

            /// The section arithmetic of a storage type.
            template <typename V>
            struct allpass_arithmetic;

            /// The floating formats: everything in F.
            template <typename F>
            struct floating_allpass {
                using state  = F; ///< a joint's value
                using coeff1 = F; ///< a first-order coefficient
                using coeff2 = F; ///< a second-order coefficient

                static constexpr coeff1 make_coeff1(double a) noexcept { return static_cast<F>(a); }
                static constexpr coeff2 make_coeff2(double c) noexcept { return static_cast<F>(c); }
                static constexpr state  input(F x) noexcept { return x; }
                static constexpr F      output(state y) noexcept { return y; }
                static constexpr F output_mean2(state a, state b) noexcept { return static_cast<F>(0.5) * (a + b); }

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

            template <>
            struct allpass_arithmetic<float> : floating_allpass<float> {};
            template <>
            struct allpass_arithmetic<double> : floating_allpass<double> {};

            /// x - y modulo 2^64: the difference node, exact whenever it fits.
            constexpr std::int64_t wrapping_difference(std::int64_t x, std::int64_t y) noexcept {
                return twos_complement<std::int64_t>(static_cast<std::uint64_t>(x) - static_cast<std::uint64_t>(y));
            }

            /// Q15: Q2.29 int32 states, Q0.31 and Q2.30 coefficients, 64-bit products and sums.
            template <>
            struct allpass_arithmetic<std::int16_t> {
                using state  = std::int32_t; ///< Q2.29: two integer guard bits
                using coeff1 = std::int32_t; ///< Q0.31
                using coeff2 = std::int32_t; ///< Q2.30

                static constexpr coeff1 make_coeff1(double a) noexcept {
                    return round_sat<std::int32_t>(a * 2147483648.0); // 2^31
                }
                static constexpr coeff2 make_coeff2(double c) noexcept {
                    return round_sat<std::int32_t>(c * 1073741824.0); // 2^30
                }
                static constexpr state input(std::int16_t x) noexcept { return iir_ladder<std::int16_t>::input(x); }
                /// Q2.29 to Q0.15, round half up, saturating.
                static constexpr std::int16_t output(state y) noexcept {
                    return iir_ladder<std::int16_t>::output(y, 0);
                }
                /// (a + b) / 2 to Q0.15, round half up, saturating.
                static constexpr std::int16_t output_mean2(state a, state b) noexcept {
                    const std::int64_t s = static_cast<std::int64_t>(a) + b;
                    const std::int64_t r = shift_right(s + shift_left(std::int64_t{1}, 14), 15);
                    return r > 32767 ? std::int16_t{32767}
                                     : (r < -32768 ? std::int16_t{-32768} : static_cast<std::int16_t>(r));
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
                    full +=
                        static_cast<std::uint64_t>(static_cast<std::int64_t>(c2) * (static_cast<std::int64_t>(x) - y2));
                    full += static_cast<std::uint64_t>(static_cast<std::int64_t>(c1)
                                                       * (static_cast<std::int64_t>(x1) - y1));
                    return low_word(shift_toward_zero(twos_complement<std::int64_t>(full), 30));
                }
            };

            /// Q31: Q2.60 int64 states, Q0.31 and Q2.30 coefficients, exact 96-bit products.
            template <>
            struct allpass_arithmetic<std::int32_t> {
                using state  = std::int64_t; ///< Q2.60: two integer guard bits, the top bit the difference's
                using coeff1 = std::int32_t; ///< Q0.31
                using coeff2 = std::int32_t; ///< Q2.30

                static constexpr coeff1 make_coeff1(double a) noexcept {
                    return round_sat<std::int32_t>(a * 2147483648.0); // 2^31
                }
                static constexpr coeff2 make_coeff2(double c) noexcept {
                    return round_sat<std::int32_t>(c * 1073741824.0); // 2^30
                }
                static constexpr state input(std::int32_t x) noexcept { return iir_ladder<std::int32_t>::input(x); }
                /// Q2.60 to Q0.31, round half up, saturating.
                static constexpr std::int32_t output(state y) noexcept {
                    return iir_ladder<std::int32_t>::output(y, 0);
                }
                /// (a + b) / 2 to Q0.31, round half up, saturating: the sum taken as 2 (a / 2 + b / 2)
                /// floored plus the low bits, so it never overflows.
                static constexpr std::int32_t output_mean2(state a, state b) noexcept {
                    const std::int64_t high = shift_right(a, 1) + shift_right(b, 1);
                    const auto         low  = static_cast<std::int64_t>((static_cast<std::uint64_t>(a) & 1u)
                                                                        + (static_cast<std::uint64_t>(b) & 1u));
                    const std::int64_t r =
                        shift_right(high + shift_left(std::int64_t{1}, 28) + shift_right(low, 1), 29);
                    return r > std::numeric_limits<std::int32_t>::max()
                               ? std::numeric_limits<std::int32_t>::max()
                               : (r < std::numeric_limits<std::int32_t>::min()
                                      ? std::numeric_limits<std::int32_t>::min()
                                      : static_cast<std::int32_t>(r));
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
            inline typename allpass_arithmetic<V>::state
            allpass1_path(const typename allpass_arithmetic<V>::coeff1* a, std::size_t n,
                          typename allpass_arithmetic<V>::state* s, typename allpass_arithmetic<V>::state x) noexcept {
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
    } // namespace CATENAE_ABI
} // namespace catenae

#endif // CATENAE_DETAIL_IIR_ALLPASS_H
