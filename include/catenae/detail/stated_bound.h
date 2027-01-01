/// @file stated_bound.h
/// @brief What a table may state of a bound, a latency's deviation or a residue: finite and not
/// below 0, and how a design states it.
//
// Copyright 2026 Timothy Place
//
// A deviation is a distance and a residue a bound on a magnitude, so neither is below 0, and a
// table's check refuses one that is, as it refuses one that is not finite. A design then states the
// bound as given where it is above 0 and otherwise 0, so that -0, which is not below 0, is stated
// as 0 and no design states a bound below 0.
//
// Both are comparisons with 0, in a constant and at run time alike. A thread that flushes
// subnormals to zero reads a subnormal operand as zero, so a comparison made there does not tell a
// subnormal bound from zero, of either sign: one below 0 passes, and `stated_bound()` gives 0 for
// one of either sign. Its bits would tell, which C++17 gives a constant expression no way to read.
// A residue that is subnormal means what it says (a double stage's is float's smallest positive
// value), so a table that states a residue takes it as given once `stated_bound_ok()` has passed
// it, and does not put it through `stated_bound()`.

#ifndef CATENAE_DETAIL_STATED_BOUND_H
#define CATENAE_DETAIL_STATED_BOUND_H

#include <limits>

#include "catenae/namespace.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// Whether a bound a table states is one: finite and not below 0 (false for a NaN), as the
    /// comparison reads it.
    constexpr bool stated_bound_ok(float bound) noexcept {
        return bound <= std::numeric_limits<float>::max() && bound >= 0.0f;
    }

    /// The bound a design states of one a table gave: as given where the same comparison reads it
    /// above 0, and otherwise 0.
    constexpr float stated_bound(float bound) noexcept {
        return bound > 0.0f ? bound : 0.0f;
    }

    /// States a table's numbers in the design that holds them: the latency's deviation by
    /// `stated_bound()`, the rest as given. In place, so that a table made at run time builds no
    /// second copy of its numbers.
    template <typename Numbers>
    constexpr void state_deviation(Numbers& numbers) noexcept {
        numbers.latency_deviation = detail::stated_bound(numbers.latency_deviation);
    }

} // namespace detail


CATENAE_END_NAMESPACE

#endif // CATENAE_DETAIL_STATED_BOUND_H
