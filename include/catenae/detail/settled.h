/// @file settled.h
/// @brief Whether a stage answers `settled(state)`, which an `exchange` asks and `steady` passes on.
//
// Copyright 2026 Timothy Place
//
// It is the exchange's requirement of the stage it serves and no part of the stage contract: a
// stage without it runs in a chain as any other does.

#ifndef CATENAE_DETAIL_SETTLED_H
#define CATENAE_DETAIL_SETTLED_H

#include <utility>

#include "catenae/detail/detector.h"
#include "catenae/namespace.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    template <typename Stage, typename State>
    using settled_op = decltype(static_cast<bool>(std::declval<const Stage&>().settled(std::declval<const State&>())));

    /// Whether `Stage` says of a `State` whether it reads the stage's own design alone.
    template <typename Stage, typename State>
    inline constexpr bool k_says_settled = k_is_detected<settled_op, Stage, State>;

} // namespace detail


CATENAE_END_NAMESPACE

#endif // CATENAE_DETAIL_SETTLED_H
