/// @file convert.h
/// @brief What the library's own conversions share: `k_never`, and the public conversions of
/// `catenae/narrow.h` (`narrow`, `round_sat`, `clamp_sat`), which every header here reaches
/// through this one.
// Copyright 2026 Timothy Place and the catenae contributors
#ifndef CATENAE_DETAIL_CONVERT_H
#define CATENAE_DETAIL_CONVERT_H

#include "catenae/namespace.h"
#include "catenae/narrow.h"

CATENAE_BEGIN_NAMESPACE

namespace detail {

    /// False, for a static_assert that fires only when its template is instantiated.
    template <typename... Ts>
    inline constexpr bool k_never = false;

} // namespace detail

CATENAE_END_NAMESPACE

#endif // CATENAE_DETAIL_CONVERT_H
