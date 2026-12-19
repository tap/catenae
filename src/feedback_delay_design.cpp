/// @file feedback_delay_design.cpp
/// @brief The feedback delay's designer, in float, in double and in integers for q15, q31 and
/// Q4.27: a glide's words, and the count of repeats its tail is made of.
//
// Copyright 2026 Timothy Place
//
// The glide is a critically damped second-order system, whose step response is
// 1 - (1 + w t) e^(-w t) (Ogata, "Modern Control Engineering", 5th ed., 2010, ch. 5), carried as two
// first-order sections in cascade with their pole at 1 - a. Its step reaches 1 % at w t = 6.6384, so
// a = 1 - exp(-6.6384 / glide_frames), here -expm1(-x), which keeps a's precision when the glide is
// long. Everything is in the type R the stage's words are in, each constant written in R: the float
// designer calls `expm1`, `log`, `ceil`, `floor`, `fabs` and `nextafter` in single precision and nothing
// else of the maths library, so an image that links it links no software double. The check that
// the poles stay real is exact in R by Dekker's product, which this file, compiled with
// contraction off, keeps.
//
// In fixed point everything is in integers (docs/design/feedback_delay.md 8.2.5 and 8.2.8). The
// glide's one word a = 1 - exp(-x), x = w t / G: x / 2^k in Q0.64, k the fewest halvings that put it
// under 2^-4, by one exact division; 1 - exp(-x / 2^k) by its series, each product the high word of
// 64 by 64 bits; then k times b = 2b - b^2, 1 - (1 - b)^2, which gives 1 - exp(-x) with no
// cancellation; rounded half up to a 32-bit mantissa and its shift. The count of repeats is a bound:
// its numerator log2(1e6) + log2(1 / (1 - f)) rounded up and its denominator log2(1 / f) rounded
// down, each by the bit-by-bit logarithm, a square a bit (Knuth, TAOCP vol. 1, 1.2.2, exercise 25),
// and within 2^-4 of 1 the denominator by -ln(1 - d)'s series over ln 2 rounded up; their quotient
// as two 32-bit mantissas, rounded up.

#include <cmath>
#include <cstdint>
#include <limits>

#include "catenae/feedback_delay.h"
#include "catenae/namespace.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    namespace {

        /// w t at which the critically damped step is within 1 % of its end: (1 + y) e^(-y) = 0.01.
        template <typename R>
        constexpr R k_one_percent = static_cast<R>(6.638352067993813);

        /// Veltkamp's splitter, 2^ceil(p / 2) + 1 for a precision of p bits.
        template <typename R>
        constexpr R k_splitter =
            std::numeric_limits<R>::digits == 24 ? static_cast<R>(4097.0) : static_cast<R>(134217729.0);

        /// The error of s * s, which is hi, exactly: Dekker's product over Veltkamp's split.
        template <typename R>
        R square_error(R s, R hi) noexcept {
            const R c  = k_splitter<R> * s;
            const R sh = c - (c - s);
            const R sl = s - sh;
            return (((sh * sh) - hi) + (static_cast<R>(2) * sh * sl)) + (sl * sl);
        }

        /// Whether (g + err)^2 - 4 p is negative, g + err the exact 1 - decay: g^2 = hi + lo
        /// exactly, hi - 4 p exactly by Sterbenz where they are near, the error's terms beside.
        template <typename R>
        bool complex_poles(R g, R err, R p) noexcept {
            const R hi = g * g;
            const R lo = square_error(g, hi);
            return ((hi - (static_cast<R>(4) * p)) + (lo + (static_cast<R>(2) * g * err))) < static_cast<R>(0);
        }

        template <typename R>
        feedback_delay_glide<R> glide_of(std::uint32_t glide_frames) noexcept {
            if (glide_frames == 0u) {
                return {static_cast<R>(0), static_cast<R>(0)};
            }
            const R x     = k_one_percent<R> / static_cast<R>(glide_frames);
            const R a     = -std::expm1(-x);
            const R decay = static_cast<R>(1) - (static_cast<R>(2) * a);
            // 1 - decay as a sum and its error: |1| >= |decay|.
            const R g   = static_cast<R>(1) - decay;
            const R err = (static_cast<R>(1) - g) - decay;
            R       p   = (g * g) * static_cast<R>(0.25);
            while (p > static_cast<R>(0) && complex_poles(g, err, p)) {
                p = std::nextafter(p, static_cast<R>(0));
            }
            return {decay, p};
        }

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


        /// The high 64 bits of a 64 by 64 bit product, from four 32 by 32 bit products.
        std::uint64_t high_word(std::uint64_t a, std::uint64_t b) noexcept {
            const std::uint64_t a0  = a & 0xFFFFFFFFu;
            const std::uint64_t a1  = a >> 32u;
            const std::uint64_t b0  = b & 0xFFFFFFFFu;
            const std::uint64_t b1  = b >> 32u;
            const std::uint64_t p0  = a0 * b0;
            const std::uint64_t p1  = a0 * b1;
            const std::uint64_t p2  = a1 * b0;
            const std::uint64_t mid = (p0 >> 32u) + (p1 & 0xFFFFFFFFu) + (p2 & 0xFFFFFFFFu);
            return (a1 * b1) + (p1 >> 32u) + (p2 >> 32u) + (mid >> 32u);
        }


        /// Whether the low 64 bits of a 64 by 64 bit product are not zero.
        bool low_word_nonzero(std::uint64_t a, std::uint64_t b) noexcept {
            return a * b != 0u;
        }


        /// The bits below the highest set bit of a nonzero `v`: 63 less its leading zeros.
        int top_bit(std::uint64_t v) noexcept {
            int n = 0;
            while ((v >> 1u) != 0u) {
                v >>= 1u;
                ++n;
            }
            return n;
        }


        /// w t at which the critically damped step is within 1 %, (1 + y) e^(-y) = 0.01, in Q3.61,
        /// the root rounded once.
        constexpr std::uint64_t k_one_percent_q61 = 15306997708682800365u;

        /// ln 2 in Q0.64, rounded down.
        constexpr std::uint64_t k_ln2_q64 = 12786308645202655659u;

        /// A logarithm's fraction bits.
        constexpr int k_log_bits = 48;

        /// log2(10^6) in Q8.48, rounded up: what log2_of(1000000, true) gives.
        constexpr std::uint64_t k_log2_million_up = 5610237798857366u;


        feedback_delay_fixed_glide fixed_glide_of(std::uint32_t glide_frames) noexcept {
            if (glide_frames == 0u) {
                return {0u, 0, 0};
            }
            const std::uint64_t g = glide_frames;
            int                 k = 0;
            while ((g << k) < 107u) { // x / 2^k under 2^-4 where G 2^k > 16 w t = 106.21
                ++k;
            }
            // x / 2^k in Q0.64: w t 2^3 / (G 2^k), exactly rounded down.
            std::uint64_t x = 0;
            if (k >= 3) {
                x = k_one_percent_q61 / (g << (k - 3));
            }
            else {
                const std::uint64_t q = k_one_percent_q61 / g;
                const std::uint64_t r = k_one_percent_q61 % g;
                x                     = (q << (3 - k)) + ((r << (3 - k)) / g);
            }
            // 1 - exp(-x): x - x^2/2 + x^3/6 - ..., each term the last times x / n, rounded down.
            std::uint64_t b    = 0;
            std::uint64_t term = x;
            for (std::uint64_t n = 1; term != 0u; ++n) {
                b    = (n % 2u) == 1u ? b + term : b - term;
                term = high_word(term, x) / (n + 1u);
            }
            // k times b = 2b - ceil(b^2 / 2^64): (b (2^65 - b)) / 2^64 rounded down, modulo 2^64.
            for (int i = 0; i < k; ++i) {
                const std::uint64_t square = high_word(b, b) + (low_word_nonzero(b, b) ? 1u : 0u);
                b                          = (b << 1u) - square;
            }
            const int     s     = 63 - top_bit(b); // b in [2^(63 - s), 2^(64 - s))
            const int     sh    = 32 - s;
            std::uint64_t m     = (b + (std::uint64_t{1} << (sh - 1))) >> sh;
            int           shift = 32 + s;
            if (m == (std::uint64_t{1} << 32u)) {
                m = std::uint64_t{1} << 31u;
                shift -= 1;
            }
            return {static_cast<std::uint32_t>(m), shift, top_bit(g) - 4};
        }


        /// log2 of `m` 2^-62 in [1, 2) as Q0.48, rounded down: a square a bit, each truncated.
        std::uint64_t log2_fraction(std::uint64_t m) noexcept {
            std::uint64_t r = 0;
            std::uint64_t y = m;
            for (int i = 0; i < k_log_bits; ++i) {
                const std::uint64_t hi = high_word(y, y);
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
            const int           e = top_bit(n);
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
            const int n = top_bit(v) - 31;
            return n >= 0 ? mantissa{v >> static_cast<unsigned>(n), e + n}
                          : mantissa{v << static_cast<unsigned>(-n), e + n};
        }


        /// `v` 2^e with its mantissa in [2^31, 2^32], rounded up.
        mantissa mantissa_up(std::uint64_t v, int e) noexcept {
            const int n = top_bit(v) - 31;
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
                    power = high_word(power, x);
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


    feedback_delay_glide<float> feedback_delay_glide_of(std::uint32_t glide_frames, float) noexcept {
        return glide_of<float>(glide_frames);
    }


    feedback_delay_glide<double> feedback_delay_glide_of(std::uint32_t glide_frames, double) noexcept {
        return glide_of<double>(glide_frames);
    }


    std::uint64_t feedback_delay_repeats(float feedback) noexcept {
        return repeats_of(feedback);
    }


    std::uint64_t feedback_delay_repeats(double feedback) noexcept {
        return repeats_of(feedback);
    }


    feedback_delay_fixed_glide feedback_delay_glide_fixed(std::uint32_t glide_frames) noexcept {
        return fixed_glide_of(glide_frames);
    }


    std::uint64_t feedback_delay_repeats_fixed(std::int32_t feedback) noexcept {
        return fixed_repeats_of(feedback);
    }

} // namespace detail


CATENAE_END_NAMESPACE
