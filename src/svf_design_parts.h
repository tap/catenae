/// @file svf_design_parts.h
/// @brief What the designers of state-variable sections share: the tangent that makes a section's
/// `g`, and the Butterworth Qs of an order (a private header of the compiled core).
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

} // namespace detail


CATENAE_END_NAMESPACE

#endif // CATENAE_SRC_SVF_DESIGN_PARTS_H
