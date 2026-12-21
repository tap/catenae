/// @file feedback_delay_design.cpp
/// @brief The feedback delay's count of repeats, in float, in double and in integers for q15, q31
/// and Q4.27: the periods its tail is made of. Its glide's words are `glide_design.cpp`'s.
//
// Copyright 2026 Timothy Place
//
// In float and double the count is ceil(log(1e-6 (1 - |f|)) / log |f|), in the format: the float
// designer calls `log`, `ceil`, `floor` and `fabs` in single precision and nothing else of the maths
// library, so an image that links it links no software double.
//
// In fixed point everything is in integers (docs/design/feedback_delay.md 8.2.8). The count of
// repeats is a bound: its numerator log2(1e6) + log2(1 / (1 - f)) rounded up and its denominator
// log2(1 / f) rounded down, each by the bit-by-bit logarithm, a square a bit (Knuth, TAOCP vol. 1,
// 1.2.2, exercise 25), and within 2^-4 of 1 the denominator by -ln(1 - d)'s series over ln 2
// rounded up; their quotient as two 32-bit mantissas, rounded up.

#include <cmath>
#include <cstdint>

#include "catenae/feedback_delay.h"
#include "catenae/namespace.h"
#include "wide_product.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    namespace {

        /// The whole number `n` on [0, 2^64) as an integer, by two words of 32 bits: where `float` is
        /// hardware and `double` software, a conversion of 64 bits is the library's, which works
        /// in `double`. Each step is exact: n / 2^32 and its floor, and n less that times 2^32, a
        /// whole number below 2^32 in the ulps of n.
        template <typename R>
        std::uint64_t whole_of(R n) noexcept {
            const R high = std::floor(n * static_cast<R>(2.3283064365386962890625e-10));
            const R low  = n - (high * static_cast<R>(4294967296.0));
            return (std::uint64_t{static_cast<std::uint32_t>(high)} << 32u) | static_cast<std::uint32_t>(low);
        }


        template <typename R>
        std::uint64_t repeats_of(R feedback) noexcept {
            const R fb = std::fabs(feedback);
            if (!(fb > static_cast<R>(0))) {
                return 0u;
            }
            const R n = std::ceil(std::log(static_cast<R>(1e-6) * (static_cast<R>(1) - fb)) / std::log(fb));
            if (!(n < static_cast<R>(18446744073709551616.0))) {
                return UINT64_MAX;
            }
            return n > static_cast<R>(0) ? whole_of(n) : 0u;
        }


        /// ln 2 in Q0.64, rounded down.
        constexpr std::uint64_t k_ln2_q64 = 12786308645202655659u;

        /// A logarithm's fraction bits.
        constexpr int k_log_bits = 48;

        /// log2(10^6) in Q8.48, rounded up: what log2_of(1000000, true) gives.
        constexpr std::uint64_t k_log2_million_up = 5610237798857366u;


        /// log2 of `m` 2^-62 in [1, 2) as Q0.48, rounded down: a square a bit, each truncated.
        std::uint64_t log2_fraction(std::uint64_t m) noexcept {
            std::uint64_t r = 0;
            std::uint64_t y = m;
            for (int i = 0; i < k_log_bits; ++i) {
                const std::uint64_t hi = wide::high_word(y, y);
                const std::uint64_t lo = y * y;
                y                      = (hi << 2u) | (lo >> 62u);
                if (y >= (std::uint64_t{1} << 63u)) {
                    y >>= 1u;
                    r |= std::uint64_t{1} << static_cast<unsigned>(k_log_bits - 1 - i);
                }
            }
            return r;
        }


        /// log2 of a positive `n` below 2^62 as Q8.48, rounded down, or one more where `up`.
        std::uint64_t log2_of(std::uint64_t n, bool up) noexcept {
            const int           e = wide::top_bit(n);
            const std::uint64_t v = (static_cast<std::uint64_t>(e) << static_cast<unsigned>(k_log_bits))
                                    + log2_fraction(n << static_cast<unsigned>(62 - e));
            return up ? v + 1u : v;
        }


        /// A mantissa of 32 bits and its exponent: m 2^e.
        struct mantissa {
            std::uint64_t m;
            int           e;
        };


        /// `v` 2^e with its mantissa in [2^31, 2^32), rounded down.
        mantissa mantissa_down(std::uint64_t v, int e) noexcept {
            const int n = wide::top_bit(v) - 31;
            return n >= 0 ? mantissa{v >> static_cast<unsigned>(n), e + n}
                          : mantissa{v << static_cast<unsigned>(-n), e + n};
        }


        /// `v` 2^e with its mantissa in [2^31, 2^32], rounded up.
        mantissa mantissa_up(std::uint64_t v, int e) noexcept {
            const int n = wide::top_bit(v) - 31;
            if (n <= 0) {
                return {v << static_cast<unsigned>(-n), e + n};
            }
            const std::uint64_t mask = (std::uint64_t{1} << static_cast<unsigned>(n)) - 1u;
            return {(v >> static_cast<unsigned>(n)) + ((v & mask) != 0u ? 1u : 0u), e + n};
        }


        std::uint64_t fixed_repeats_of(std::int32_t feedback) noexcept {
            const std::uint64_t f = feedback < 0 ? std::uint64_t{0} - static_cast<std::uint64_t>(std::int64_t{feedback})
                                                 : static_cast<std::uint64_t>(feedback);
            if (f == 0u) {
                return 0u;
            }
            const std::uint64_t one = std::uint64_t{1} << 30u;
            const std::uint64_t d   = one - f;
            // log2(1e6) + 30 - log2(d), rounded up.
            const std::uint64_t num =
                k_log2_million_up + (std::uint64_t{30} << static_cast<unsigned>(k_log_bits)) - log2_of(d, false);
            mantissa den{0u, 0};
            if (d <= (std::uint64_t{1} << 26u)) {
                // -ln(1 - x), x = d 2^-30: x + x^2/2 + ..., each term rounded down, in Q0.64.
                const std::uint64_t x     = d << 34u;
                std::uint64_t       total = 0;
                std::uint64_t       power = x;
                for (std::uint64_t n = 1; power != 0u; ++n) {
                    total += power / n;
                    power = wide::high_word(power, x);
                }
                const mantissa t   = mantissa_down(total, -64);
                const mantissa ln2 = mantissa_up(k_ln2_q64, -64);
                den                = mantissa_down((t.m << 31u) / ln2.m, t.e - ln2.e - 31);
            }
            else {
                den = mantissa_down((std::uint64_t{30} << static_cast<unsigned>(k_log_bits)) - log2_of(f, true),
                                    -k_log_bits);
            }
            const mantissa      n  = mantissa_up(num, -k_log_bits);
            const std::uint64_t q  = ((n.m << 31u) + den.m - 1u) / den.m; // rounded up
            const int           sh = n.e - den.e - 31;
            if (sh >= 0) {
                return q << static_cast<unsigned>(sh);
            }
            const std::uint64_t mask = (std::uint64_t{1} << static_cast<unsigned>(-sh)) - 1u;
            return (q >> static_cast<unsigned>(-sh)) + ((q & mask) != 0u ? 1u : 0u);
        }

    } // namespace


    std::uint64_t feedback_delay_repeats(float feedback) noexcept {
        return repeats_of(feedback);
    }


    std::uint64_t feedback_delay_repeats(double feedback) noexcept {
        return repeats_of(feedback);
    }


    std::uint64_t feedback_delay_repeats_fixed(std::int32_t feedback) noexcept {
        return fixed_repeats_of(feedback);
    }

} // namespace detail


CATENAE_END_NAMESPACE
