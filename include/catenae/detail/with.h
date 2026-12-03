/// @file with.h
/// @brief What a spec's and a design's `with_...()` setters return: a copy with one member replaced.
// Copyright 2026 Timothy Place and the catenae contributors
//
// A spec is an aggregate of numbers, and C++17 has no designated initialisers, so each member
// has a setter that names it: `compressor_spec{}.with_threshold_db(-18.0).with_ratio(4.0)`.
// A setter returns a copy and leaves its object alone, so a chain of them is one constant
// expression and a spec built that way is still a constant.
#ifndef CATENAE_DETAIL_WITH_H
#define CATENAE_DETAIL_WITH_H

#include "catenae/namespace.h"

CATENAE_BEGIN_NAMESPACE

namespace detail {

    /// `spec` with `member` replaced by `value`, every other member as it was.
    template <typename Spec, typename T>
    constexpr Spec with(Spec spec, T Spec::*member, T value) noexcept {
        spec.*member = value;
        return spec;
    }

} // namespace detail

CATENAE_END_NAMESPACE

#endif // CATENAE_DETAIL_WITH_H
