/// @file feedback_delay_design.cpp
/// @brief The feedback delay's designer, in float and in double: a glide's two words, and the
/// count of repeats its tail is made of.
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

} // namespace detail


CATENAE_END_NAMESPACE
