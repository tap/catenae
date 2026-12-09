/// @file fft_trig.h
/// @brief The floating engine's trigonometry: cos and sin of 2 pi k / 2^L in integer arithmetic.
//
// Copyright 2026 Timothy Place
//
// Ported from DspTap's srdif_trig (include/tap/dsp/fft/srdif.h, NOTICE.md). A private header of
// the compiled core. Every function is constexpr in C++17, so a table can be a constant; the
// same functions build a table at run time into a caller's storage, with the same bits.
//
// Why not libm. A table built from std::cos and std::sin is only as portable as the last bit
// of each C library, so every output bit of a transform would be pinned per library. Here the
// table is a function of (k, L) alone: unsigned 64-bit integer arithmetic, then one exact
// conversion of an at most 53-bit integer and an exact power-of-two scaling (to_sample). It
// also keeps libm out of an image that uses the engine.
//
// Method (first_octant). theta = 2 pi k / (f 2^L), 0 < k <= f 2^L / 8, f odd, is formed as
// the 128-bit product P = k floor(2 pi 2^61) (a relative error of 2^-63 from the truncated
// constant), divided by f in 16-bit digits, Q = floor(P / f), and read as Q0.64 (absolute) for
// y = theta^2 and normalized (relative) for the products that keep precision at small angles.
// A power of two's grid has its own entry, first_octant(k, L), which divides nothing and reads
// P as Q, so its values are the same bits as before the factor and an image that makes only a
// power of two's tables links no division; at f = 3, 5 and 15 the angle's relative error is 1.13, 3.04 and 3.04 times
// 2^-63. Horner's rule in Q0.64 gives
// tc = (1 - cos) / y and ts = (1 - sin / theta) / y from the Maclaurin coefficients 1/(2j)!
// (j <= 10) and 1/(2j + 1)! (j <= 9), each floor(2^64 / n!); every intermediate is positive
// and below 1. Then cos = 1 - y tc and 1 - sin = 1 - theta (1 - y ts) in Q0.64, and
// sin = theta (1 - y ts) and 1 - cos = theta^2 tc with the normalized theta.
// D. E. Knuth, The Art of Computer Programming vol. 2, 3rd ed., sec. 4.3.1 (the
// multiple-precision products) and sec. 4.6.4 (Horner's rule).
//
// Accuracy, as DspTap measured it against __float128 over every k of every 2^L, L = 3 to 30:
// the 64-bit mantissa is within 13.44 units of its last place; rounded to float every value
// is the correctly rounded one; a double is within 0.5052 ulp of the exact value. At f = 3, 5
// and 15, over every first-octant angle of every length of the set to 2^21, within 12.68, 11.90
// and 11.91 units, every float correctly rounded and every double within 0.5036 ulp
// (docs/sketches/fft_lengths/measure.sh trig and audit_checks.sh trig21).

#ifndef CATENAE_SRC_FFT_TRIG_H
#define CATENAE_SRC_FFT_TRIG_H

#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>

#include "catenae/compiler.h"
#include "catenae/namespace.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    namespace fft_trig {

        /// A non-negative value m x 2^e, m normalized (bit 63 set) or zero.
        struct wide_real {
            std::uint64_t m;
            int           e;
        };

        /// floor(a b / 2^64), exact, from four 32 x 32 -> 64 products.
        constexpr std::uint64_t mul_hi(std::uint64_t a, std::uint64_t b) noexcept {
            const std::uint64_t a_lo = a & 0xffffffffu;
            const std::uint64_t a_hi = a >> 32u;
            const std::uint64_t b_lo = b & 0xffffffffu;
            const std::uint64_t b_hi = b >> 32u;
            const std::uint64_t ll   = a_lo * b_lo;
            const std::uint64_t lh   = a_lo * b_hi;
            const std::uint64_t hl   = a_hi * b_lo;
            const std::uint64_t hh   = a_hi * b_hi;
            const std::uint64_t mid  = (ll >> 32u) + (lh & 0xffffffffu) + (hl & 0xffffffffu);
            return hh + (lh >> 32u) + (hl >> 32u) + (mid >> 32u);
        }

        /// The number of leading zero bits of m != 0, by halving the window.
        constexpr int leading_zeros(std::uint64_t m) noexcept {
            int           z     = 0;
            std::uint64_t probe = m;
            for (unsigned width = 32u; width > 0u; width /= 2u) {
                if ((probe >> (64u - width)) == 0u) {
                    z += static_cast<int>(width);
                    probe <<= width;
                }
            }
            return z;
        }

        /// m x 2^e normalized so that bit 63 of m is set (or zero).
        constexpr wide_real normalized(std::uint64_t m, int e) noexcept {
            if (m == 0u) {
                return {0u, 0};
            }
            const int z = leading_zeros(m);
            return {m << static_cast<unsigned>(z), e - z};
        }

        /// floor(2^64 / d) for d >= 2.
        constexpr std::uint64_t reciprocal_q64(std::uint64_t d) noexcept {
            const std::uint64_t all = ~std::uint64_t{0};
            std::uint64_t       q   = all / d;
            if (all % d == d - 1u) {
                ++q; // d divides 2^64
            }
            return q;
        }

        /// n!, for n <= 20.
        constexpr std::uint64_t factorial(unsigned n) noexcept {
            std::uint64_t f = 1u;
            for (unsigned i = 2u; i <= n; ++i) {
                f *= i;
            }
            return f;
        }

        /// The Maclaurin coefficients in Q0.64: cos_c[j] = floor(2^64 / (2j)!) for j = 1 to 10,
        /// sin_c[j] = floor(2^64 / (2j + 1)!) for j = 1 to 9 (entry 0 unused in both).
        struct maclaurin {
            std::uint64_t cos_c[11];
            std::uint64_t sin_c[10];
        };

        constexpr maclaurin make_maclaurin() noexcept {
            maclaurin c{};
            for (unsigned j = 1u; j <= 10u; ++j) {
                c.cos_c[j] = reciprocal_q64(factorial(2u * j));
            }
            for (unsigned j = 1u; j <= 9u; ++j) {
                c.sin_c[j] = reciprocal_q64(factorial(2u * j + 1u));
            }
            return c;
        }

        /// 2 pi in Q3.61, truncated: floor(2 pi 2^61).
        constexpr std::uint64_t k_two_pi_q61 = 0xc90fdaa22168c234u;

        /// cos, sin, 1 - cos and 1 - sin at one first-octant angle, each with relative precision.
        struct octant_values {
            wide_real cos;
            wide_real sin;
            wide_real one_minus_cos;
            wide_real one_minus_sin;
        };

        /// A 128-bit value, hi:lo.
        struct wide_uint {
            std::uint64_t hi;
            std::uint64_t lo;
        };

        /// floor(v / d) for 0 < d < 2^16, by long division in 16-bit digits: each partial
        /// remainder is below d, so a digit's dividend is below 2^32 and each division is a 32-bit
        /// one, an instruction on the M profile's cores where a 64-bit one is a library routine.
        constexpr wide_uint divided(wide_uint v, std::uint32_t d) noexcept {
            std::uint32_t r = 0u;
            wide_uint     q{0u, 0u};
            for (unsigned i = 0u; i < 8u; ++i) {
                const std::uint64_t word  = i < 4u ? v.hi : v.lo;
                const unsigned      shift = 48u - 16u * (i % 4u);
                const std::uint32_t t     = (r << 16u) | static_cast<std::uint32_t>((word >> shift) & 0xffffu);
                std::uint64_t&      out   = i < 4u ? q.hi : q.lo;
                out                       = (out << 16u) | (t / d);
                r                         = t % d;
            }
            return q;
        }

        /// The four values at theta = 2 pi Q 2^-(61 + log2n), from Q as first_octant forms it: Q is
        /// 0 at k = 0 alone.
        constexpr octant_values octant_at(const wide_uint& q, int log2n) noexcept {
            if (q.hi == 0u && q.lo == 0u) {
                return {{std::uint64_t{1} << 63u, -63}, {0u, 0}, {0u, 0}, {std::uint64_t{1} << 63u, -63}};
            }
            constexpr maclaurin c = make_maclaurin();
            // theta = Q 2^-(61 + log2n).
            const std::uint64_t p_hi = q.hi;
            const std::uint64_t p_lo = q.lo;
            // theta in Q0.64 (absolute): Q >> (log2n - 3), below 2^64 in the first octant.
            const auto          s       = static_cast<unsigned>(log2n - 3);
            const std::uint64_t theta_q = s == 0u ? p_lo : (p_lo >> s) | (p_hi << (64u - s));
            // theta with relative precision: Q's top 64 bits.
            wide_real theta{};
            if (p_hi != 0u) {
                const auto z = static_cast<unsigned>(leading_zeros(p_hi));
                theta = {z == 0u ? p_hi : (p_hi << z) | (p_lo >> (64u - z)), 64 - static_cast<int>(z) - 61 - log2n};
            }
            else {
                theta = normalized(p_lo, -61 - log2n);
            }
            // y = theta^2 in Q0.64 (theta <= pi/4, so y < 0.62).
            const std::uint64_t y  = mul_hi(theta_q, theta_q);
            std::uint64_t       tc = c.cos_c[10];
            for (std::size_t j = 9u; j >= 1u; --j) {
                tc = c.cos_c[j] - mul_hi(y, tc);
            }
            std::uint64_t ts = c.sin_c[9];
            for (std::size_t j = 8u; j >= 1u; --j) {
                ts = c.sin_c[j] - mul_hi(y, ts);
            }
            const std::uint64_t cos_q   = std::uint64_t{0} - mul_hi(y, tc); // 1 - y tc, in (0.707, 1)
            const std::uint64_t sinc_q  = std::uint64_t{0} - mul_hi(y, ts); // sin(theta) / theta
            const std::uint64_t sin_abs = mul_hi(theta_q, sinc_q);          // sin theta, Q0.64
            const wide_real     y_rel   = normalized(mul_hi(theta.m, theta.m), 2 * theta.e + 64);
            octant_values       r{};
            r.cos           = {cos_q, -64};
            r.sin           = normalized(mul_hi(theta.m, sinc_q), theta.e);
            r.one_minus_cos = normalized(mul_hi(y_rel.m, tc), y_rel.e);
            r.one_minus_sin = normalized(std::uint64_t{0} - sin_abs, -64);
            return r;
        }

        /// The four values at theta = 2 pi k / 2^log2n: a power of two's grid, nothing divided.
        /// @pre 0 <= k <= 2^log2n / 8 and 3 <= log2n <= 33.
        CATENAE_ALWAYS_INLINE constexpr octant_values first_octant(std::uint64_t k, int log2n) noexcept {
            // P = k (2 pi 2^61), exact in 128 bits.
            return octant_at({mul_hi(k, k_two_pi_q61), k * k_two_pi_q61}, log2n);
        }

        /// The four values at theta = 2 pi k / (f 2^log2n), P divided by f first: Q = floor(P / f).
        /// @pre f odd and below 2^16, 0 <= k <= f 2^log2n / 8, 3 <= log2n and f 2^log2n <= 2^33.
        CATENAE_ALWAYS_INLINE constexpr octant_values first_octant(std::uint64_t k, int log2n,
                                                                   std::uint32_t f) noexcept {
            return octant_at(divided({mul_hi(k, k_two_pi_q61), k * k_two_pi_q61}, f), log2n);
        }

        /// The first octant of a power of two's grid as the tables read it, computed at each
        /// angle asked for.
        struct power_of_two_source {
            int log2n; ///< L of the grid 2^L

            constexpr octant_values operator()(std::uint64_t k) const noexcept {
                return first_octant(k, log2n);
            }
        };

        /// The first octant of a grid f 2^L as the tables read it, computed at each angle asked for.
        struct octant_source {
            int           log2n; ///< L of the grid f 2^L
            std::uint32_t f;     ///< its odd factor

            constexpr octant_values operator()(std::uint64_t k) const noexcept {
                return first_octant(k, log2n, f);
            }
        };

        /// The first octant of a grid as the tables read it, computed once into an array.
        struct octant_list {
            const octant_values* values; ///< k = 0 to f 2^L / 8

            constexpr octant_values operator()(std::uint64_t k) const noexcept {
                return values[k];
            }
        };

        /// v / 2, exactly.
        constexpr wide_real halved(wide_real v) noexcept {
            return v.m == 0u ? v : wide_real{v.m, v.e - 1};
        }

        /// The T nearest m x 2^e, ties to even on the 64-bit mantissa; a normal T.
        template <typename T>
        constexpr T to_sample(wide_real v) noexcept {
            static_assert(std::numeric_limits<T>::is_iec559, "catenae: IEEE 754 binary32 or binary64");
            if (v.m == 0u) {
                return T(0);
            }
            constexpr auto      p    = static_cast<unsigned>(std::numeric_limits<T>::digits);
            std::uint64_t       keep = v.m >> (64u - p);
            const std::uint64_t rest = v.m << p;
            constexpr auto      half = std::uint64_t{1} << 63u;
            if (rest > half || (rest == half && (keep & 1u) != 0u)) {
                ++keep;
            }
            // keep has at most p + 1 bits, so the conversion is exact; each scaling step is a
            // power of two in the normal range, so each product is exact.
            T   x = static_cast<T>(keep);
            int e = v.e + 64 - static_cast<int>(p);
            while (e < 0) {
                const int step = e < -60 ? 60 : -e;
                x              = x / static_cast<T>(std::uint64_t{1} << static_cast<unsigned>(step));
                e += step;
            }
            while (e > 0) {
                const int step = e > 60 ? 60 : e;
                x              = x * static_cast<T>(std::uint64_t{1} << static_cast<unsigned>(step));
                e -= step;
            }
            return x;
        }

    } // namespace fft_trig

} // namespace detail


CATENAE_END_NAMESPACE

#endif // CATENAE_SRC_FFT_TRIG_H
