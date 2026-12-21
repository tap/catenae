/// @file glide_design.cpp
/// @brief The glide's designer, which `feedback_delay` and `multitap` share: its two words in float
/// and in double, and its one word in integers for q15, q31 and Q4.27.
//
// Copyright 2026 Timothy Place
//
// The glide is a critically damped second-order system, whose step response is
// 1 - (1 + w t) e^(-w t) (Ogata, "Modern Control Engineering", 5th ed., 2010, ch. 5), carried as two
// first-order sections in cascade with their pole at 1 - a. Its step reaches 1 % at w t = 6.6384, so
// a = 1 - exp(-6.6384 / glide_frames), here -expm1(-x), which keeps a's precision when the glide is
// long. Everything is in the type R the stage's words are in, each constant written in R: the float
// designer calls `expm1` and `nextafter` in single precision and nothing else of the maths library,
// so an image that links it links no software double. The check that the poles stay real is exact in
// R by Dekker's product, which this file, compiled with contraction off, keeps.
//
// In fixed point everything is in integers (docs/design/feedback_delay.md 8.2.5). The glide's one
// word a = 1 - exp(-x), x = w t / G: x / 2^k in Q0.64, k the fewest halvings that put it under 2^-4,
// by one exact division; 1 - exp(-x / 2^k) by its series, each product the high word of 64 by 64
// bits; then k times b = 2b - b^2, 1 - (1 - b)^2, which gives 1 - exp(-x) with no cancellation;
// rounded half up to a 32-bit mantissa and its shift.

#include <cmath>
#include <cstdint>
#include <limits>

#include "catenae/detail/glide.h"
#include "catenae/namespace.h"
#include "wide_product.h"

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
        glide_words<R> words_of(std::uint32_t glide_frames) noexcept {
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

        /// w t at which the critically damped step is within 1 %, (1 + y) e^(-y) = 0.01, in Q3.61,
        /// the root rounded once.
        constexpr std::uint64_t k_one_percent_q61 = 15306997708682800365u;

        glide_fixed_words fixed_glide_of(std::uint32_t glide_frames) noexcept {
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
                term = wide::high_word(term, x) / (n + 1u);
            }
            // k times b = 2b - ceil(b^2 / 2^64): (b (2^65 - b)) / 2^64 rounded down, modulo 2^64.
            for (int i = 0; i < k; ++i) {
                const std::uint64_t square = wide::high_word(b, b) + (wide::low_word_nonzero(b, b) ? 1u : 0u);
                b                          = (b << 1u) - square;
            }
            const int     s     = 63 - wide::top_bit(b); // b in [2^(63 - s), 2^(64 - s))
            const int     sh    = 32 - s;
            std::uint64_t m     = (b + (std::uint64_t{1} << (sh - 1))) >> sh;
            int           shift = 32 + s;
            if (m == (std::uint64_t{1} << 32u)) {
                m = std::uint64_t{1} << 31u;
                shift -= 1;
            }
            return {static_cast<std::uint32_t>(m), shift, wide::top_bit(g) - 4};
        }

    } // namespace


    glide_words<float> glide_of(std::uint32_t glide_frames, float) noexcept {
        return words_of<float>(glide_frames);
    }


    glide_words<double> glide_of(std::uint32_t glide_frames, double) noexcept {
        return words_of<double>(glide_frames);
    }


    glide_fixed_words glide_fixed(std::uint32_t glide_frames) noexcept {
        return fixed_glide_of(glide_frames);
    }

} // namespace detail


CATENAE_END_NAMESPACE
