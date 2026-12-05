/// @file narrow.h
/// @brief `narrow`, `round_sat` and `clamp_sat`: the three deliberate conversions to an integer type.
///
/// Every conversion to an integer type that could change a value is one of three functions, so a
/// reviewer can find each. `narrow<To>(v)` is an integer as another integer type, its value
/// unchanged: the identity when the two types are one, so no cast is useless where, say,
/// `std::int32_t` is `int`. It checks at the audit level that `To` holds the value; at the boundary
/// level a value `To` cannot hold wraps as a `static_cast` does. `round_sat<I>(x)` is a `double`
/// rounded half away from zero and saturated at `I`'s limits: how a coefficient or a level becomes
/// a fixed-point word. `clamp_sat<I>(a)` is a 64-bit accumulator saturated at `I`'s limits: the
/// last step of a sum of products, after its one rounding. Neither of those two can fail. A sample
/// format's own rounding is not theirs: it is `sample_traits<S>::finalize`, round half up.
///
/// | Contract    |                                                                                            |
/// |-------------|--------------------------------------------------------------------------------------------|
/// | For         | fixed point, and any conversion between fixed-width integers and `int`, `long` or `size_t` |
/// | `narrow`    | `narrow<To>(v)`: an integer as another integer type, its value unchanged                   |
/// | `round_sat` | `round_sat<I>(x)`: a `double` rounded half away from zero and saturated at `I`'s limits    |
/// | `clamp_sat` | `clamp_sat<I>(a)`: a 64-bit accumulator saturated at `I`'s limits                          |
/// | Types       | `To` and `From` integer types; `I` a signed integer type                                   |
/// | Checked     | `narrow`, at the audit level (`check::invariant`); the other two cannot fail               |
/// | Limits      | `round_sat` of a NaN                                                                       |
///
/// Its requirements, @reqref{CAT-CONVERT-001}, @reqref{CAT-NARROW-001} and @reqref{CAT-NARROW-002},
/// are in `requirements/narrow.sdoc`, its limit @reqref{CAT-NARROW-002}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_NARROW_H
#define CATENAE_NARROW_H

#include <cstdint>
#include <limits>
#include <type_traits>

#include "catenae/check.h"
#include "catenae/namespace.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// Whether an integer is below zero, with no comparison an unsigned type makes trivially.
    template <typename I>
    constexpr bool is_negative(I value) noexcept {
        if constexpr (std::is_signed<I>::value) {
            return value < I{};
        }
        else {
            static_cast<void>(value);
            return false;
        }
    }

} // namespace detail


/// `from` as a `To`; the value must be one `To` holds (checked at the audit level).
template <typename To, typename From>
constexpr To narrow(From from) noexcept {
    static_assert(std::is_integral<To>::value && std::is_integral<From>::value,
                  "catenae: narrow converts between integer types");
    if constexpr (std::is_same<To, From>::value) {
        return from;
    }
    else {
        const auto to = static_cast<To>(from);
        // Same value, and same sign: the round trip and the comparison with zero.
        detail::check_audit(static_cast<From>(to) == from && detail::is_negative(to) == detail::is_negative(from),
                            check::invariant);
        return to;
    }
}


/// A double rounded half away from zero and saturated to a signed integer type.
template <typename I>
constexpr I round_sat(double v) noexcept {
    constexpr double lo = static_cast<double>(std::numeric_limits<I>::min());
    constexpr double hi = static_cast<double>(std::numeric_limits<I>::max());
    const double     r  = v < 0.0 ? v - 0.5 : v + 0.5;
    if (r <= lo) {
        return std::numeric_limits<I>::min();
    }
    if (r >= hi) {
        return std::numeric_limits<I>::max();
    }
    return static_cast<I>(r);
}


/// A 64-bit accumulator saturated to a narrower signed integer type.
template <typename I>
constexpr I clamp_sat(std::int64_t v) noexcept {
    constexpr auto lo = static_cast<std::int64_t>(std::numeric_limits<I>::min());
    constexpr auto hi = static_cast<std::int64_t>(std::numeric_limits<I>::max());
    return narrow<I>(v < lo ? lo : (v > hi ? hi : v));
}


CATENAE_END_NAMESPACE

#endif // CATENAE_NARROW_H
