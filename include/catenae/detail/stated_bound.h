/// @file stated_bound.h
/// @brief What a table may state of a bound, a latency's deviation or a filter bank's residue: finite
/// and not below 0, and how a design states it.
//
// Copyright 2026 Timothy Place
//
// A deviation is a distance and a residue a bound on a magnitude, so neither is below 0. That is asked
// here of the deviation of every table that states one, and of a residue by the filter bank's table
// alone: the other designs ask only that a residue is finite and state it as given, one below 0 among
// them. What is asked of a bound here is that it is finite and not below 0, so a
// table's check refuses one that is, as it refuses one that is not finite. A design then states the
// bound as given where it is not zero and as 0 where it is, so that -0, which is not below 0, is
// stated as 0 and no design states a bound below 0.
//
// Both read the bound's bits (`detail/float_bits.h`), in a constant and at run time alike, and not
// a comparison with 0: a thread that flushes subnormals to zero reads a subnormal operand as zero,
// so a comparison made there would pass a subnormal bound below 0 and would state no residue where
// a subnormal one is stated (a double stage's is float's smallest positive value). By its bits a
// subnormal bound is refused below 0 and stated as given above it, whatever the thread's setting.

#ifndef CATENAE_DETAIL_STATED_BOUND_H
#define CATENAE_DETAIL_STATED_BOUND_H

#include "catenae/detail/float_bits.h"
#include "catenae/namespace.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// Whether a bound a table states is one: finite and not below 0 (false for a NaN), by its
    /// bits, so a subnormal below 0 is none whatever the thread's flush-to-zero setting.
    constexpr bool stated_bound_ok(float bound) noexcept {
        return detail::float_is_finite_not_below_zero(bound);
    }

    /// The bound a design states of one a table gave: as given where it is not zero, a subnormal
    /// among them, and 0 where it is zero of either sign.
    constexpr float stated_bound(float bound) noexcept {
        return detail::float_is_zero(bound) ? 0.0f : bound;
    }

    /// Chooses the private constructor by which a table's design states its bounds. A constructor and
    /// not a named object that `from_table()` changes and returns: MSVC, as it evaluates a constant of
    /// a function's own, holds such an object's private constructor to the function's access and refuses it.
    struct from_a_table {};

    /// States a table's numbers in the design that holds them: the latency's deviation by
    /// `stated_bound()`, the rest as given. In place, so that a table made at run time builds no
    /// second copy of its numbers.
    template <typename Numbers>
    constexpr void state_deviation(Numbers& numbers) noexcept {
        numbers.latency_deviation = detail::stated_bound(numbers.latency_deviation);
    }

    /// The same, and the residue by `stated_bound()` too, for a table whose check reads the
    /// residue's sign.
    template <typename Numbers>
    constexpr void state_bounds(Numbers& numbers) noexcept {
        numbers.latency_deviation = detail::stated_bound(numbers.latency_deviation);
        numbers.flush_residue     = detail::stated_bound(numbers.flush_residue);
    }

} // namespace detail


CATENAE_END_NAMESPACE

#endif // CATENAE_DETAIL_STATED_BOUND_H
