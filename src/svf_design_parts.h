/// @file svf_design_parts.h
/// @brief What the designers of state-variable sections share: the tangent that makes a section's
/// `g`, the Butterworth Qs of an order, and the constants and the three small functions their tails
/// are made with (a private header of the compiled core).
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
#include <limits>

#include "catenae/detail/band_nodes.h"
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

} // namespace detail


CATENAE_END_NAMESPACE

#endif // CATENAE_SRC_SVF_DESIGN_PARTS_H
