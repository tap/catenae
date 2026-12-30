/// @file svf_design_parts.h
/// @brief What the designers of state-variable sections share: the tangent that makes a section's
/// `g`, the Butterworth Qs of an order, the constants and the three small functions their tails are
/// made with, and what a fixed-point design takes of its words (a private header of the compiled
/// core).
//
// Copyright 2026 Timothy Place
//
// Each is in the type its designer works in, so the float designers call `tanf` and link no
// software double. The Qs are band_nodes.h's, whose constant lists are made of them; here they are
// a constant for each order, so an image holds the orders its designers name and not the table of
// all sixteen.

#ifndef CATENAE_SRC_SVF_DESIGN_PARTS_H
#define CATENAE_SRC_SVF_DESIGN_PARTS_H

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

#include "catenae/detail/band_nodes.h"
#include "catenae/detail/svf_kernel.h"
#include "catenae/namespace.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    template <typename R>
    inline constexpr R k_svf_pi = static_cast<R>(3.141592653589793238462643383279502884);

    /// g = tan(pi f) of a corner f in cycles per sample, by its reciprocal above a quarter of the
    /// rate, so the argument of `tan` is never near its pole.
    template <typename R>
    inline R g_of(R f) noexcept {
        if (f <= static_cast<R>(0.25)) {
            return std::tan(k_svf_pi<R> * f);
        }
        return R{1} / std::tan(k_svf_pi<R> * (static_cast<R>(0.5) - f));
    }

    /// The Qs of the Butterworth low-pass of `Order`, 1 to 16, in R: Order / 2 of them, the
    /// sharpest last.
    template <typename R, std::size_t Order>
    constexpr std::array<R, Order / 2> butterworth_qs() noexcept {
        static_assert(Order >= 1 && Order <= k_butterworth_orders, "catenae: a Butterworth here is of order 1 to 16");
        std::array<R, Order / 2> qs{};
        std::size_t              i = 0;
        for (R& q : qs) {
            q = butterworth_q<R>(Order, i);
            ++i;
        }
        return qs;
    }

    template <typename R, std::size_t Order>
    inline constexpr std::array<R, Order / 2> k_butterworth_qs = butterworth_qs<R, Order>();

    /// Half the logarithm of 2.
    template <typename R>
    inline constexpr R k_half_ln_two = static_cast<R>(0.34657359027997264);

    /// 120 dB, in nepers: the practical tail's span.
    template <typename R>
    inline constexpr R k_practical_nepers = static_cast<R>(13.815510557964274);

    /// The logarithm of R's largest finite value over its smallest normal one.
    template <typename R>
    inline constexpr R k_range_nepers =
        std::numeric_limits<R>::digits == 24 ? static_cast<R>(176.05938380262145) : static_cast<R>(1418.1791314256482);

    /// The most a frame may be taken to remove of a pole's margin, 1 - 2^-20: the deadbeat
    /// row, both poles at 0, then decays 13.9 nepers a frame and not without bound.
    template <typename R>
    inline constexpr R k_margin_cap = static_cast<R>(0.9999990463256836);

    /// The condition past which a section's eigenvectors are taken as coincident.
    template <typename R>
    inline constexpr R k_kappa_cap = static_cast<R>(1e6);

    /// The passes the tail's recurrence may take.
    inline constexpr int k_tail_passes = 64;

    template <typename R>
    constexpr R magnitude(R x) noexcept {
        return x < R{0} ? -x : x;
    }

    template <typename R>
    constexpr R smaller(R a, R b) noexcept {
        return b < a ? b : a;
    }

    template <typename R>
    constexpr R larger(R a, R b) noexcept {
        return a < b ? b : a;
    }

    // --- A fixed-point design's words, in float --------------------------------------------------

    /// 2^-26 and 2^-30: what a row's word and a1's are worth.
    inline constexpr float k_row_lsb  = 1.490116119384765625e-8f;
    inline constexpr float k_pair_lsb = 9.31322574615478515625e-10f;

    /// ln 180, of the states' limit in the format's full scales.
    inline constexpr float k_ln_180 = 5.19295685f;

    /// x rounded to the nearest integer, a tie to the even one, for x of magnitude below 2^31:
    /// the truncation and what it left, each exact. In 32 bits it links no software double where the
    /// FPU is single: the C library's conversion of a float to 64 bits is written in double there.
    template <typename I>
    inline I nearest(float x) noexcept {
        const auto  whole = static_cast<I>(x);
        const float rest  = x - static_cast<float>(whole);
        const bool  odd   = whole % 2 != 0;
        // Past a half, away; at a half exactly, the one of the two that is even.
        if (rest > 0.5f || (!(rest < 0.5f) && odd)) {
            return whole + 1;
        }
        if (rest < -0.5f || (!(rest > -0.5f) && odd)) {
            return whole - 1;
        }
        return whole;
    }

    /// `1 - a1 - g a2` of a fixed section's words, from the integers exactly in 56 fraction bits and
    /// then rounded once to a float.
    inline float half_damping_of(std::int32_t g, std::int32_t a1, std::int32_t a2) noexcept {
        const std::int64_t half =
            (std::int64_t{k_svf_pair_one} - a1) * std::int64_t{k_svf_row_one} - static_cast<std::int64_t>(g) * a2;
        return static_cast<float>(half) * (k_row_lsb * k_pair_lsb);
    }

} // namespace detail


CATENAE_END_NAMESPACE

#endif // CATENAE_SRC_SVF_DESIGN_PARTS_H
