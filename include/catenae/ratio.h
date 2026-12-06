/// @file ratio.h
/// @brief `ratio{up, down}`: a rate, a shortfall, a lead or a latency as an exact fraction.
///
/// A stage's rate, how far its output can trail and run ahead of what it is owed, and an exact
/// latency are fractions that a chain composes, so they are kept exact: two unsigned 32-bit
/// terms, summed, subtracted, multiplied and compared in 64-bit intermediates and reduced back,
/// all `constexpr`. A difference is never below zero; that it is not is checked at the audit
/// level. C++17 takes no class as a template argument, so a template given a ratio, such as a
/// stage's rate, is given a `ratio_t<Up, Down>`, which carries it as a type and, like
/// `std::ratio`, reduces it.
///
/// | Contract   |                                                                                  |
/// |------------|----------------------------------------------------------------------------------|
/// | Fields     | `up`, `down`: unsigned 32-bit; `down` is never 0                                 |
/// | Reduced    | `reduce(r)` divides both by their gcd; a stage's `rate_ratio` is reduced         |
/// | Arithmetic | `+`, `-` (never below zero), `*`, comparison, all `constexpr` and exact          |
/// | As a type  | `ratio_t<Up, Down>::value`, reduced: C++17 takes no class as a template argument |
///
/// Its requirements, @reqref{CAT-RATIO-001} to @reqref{CAT-RATIO-004}, are in
/// `requirements/ratio.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_RATIO_H
#define CATENAE_RATIO_H

#include <cstdint>

#include "catenae/check.h"
#include "catenae/fwd.h"
#include "catenae/namespace.h"
#include "catenae/narrow.h"

CATENAE_BEGIN_NAMESPACE


/// An exact non-negative fraction, `up / down`.
struct ratio {
    std::uint32_t up;   ///< the numerator
    std::uint32_t down; ///< the denominator, never 0
};


namespace detail {

    /// The greatest common divisor, with gcd(0, n) = n.
    constexpr std::uint64_t gcd(std::uint64_t a, std::uint64_t b) noexcept {
        while (b != 0) {
            const std::uint64_t t = a % b;
            a                     = b;
            b                     = t;
        }
        return a;
    }

    /// A fraction of 64-bit terms, reduced into a ratio (its terms must then fit).
    constexpr ratio reduce64(std::uint64_t up, std::uint64_t down) noexcept {
        check_audit(down != 0, check::invariant);
        const std::uint64_t g = gcd(up, down) == 0 ? 1 : gcd(up, down);
        return ratio{narrow<std::uint32_t>(up / g), narrow<std::uint32_t>(down / g)};
    }

} // namespace detail


/// The same fraction, its terms divided by their greatest common divisor.
constexpr ratio reduce(ratio r) noexcept {
    return detail::reduce64(r.up, r.down);
}


/// Whether a ratio is in its reduced form (0 is 0/1).
constexpr bool is_reduced(ratio r) noexcept {
    return r.down != 0 && detail::gcd(r.up, r.down) == 1 && (r.up != 0 || r.down == 1);
}


/// Whether two ratios are the same fraction, reduced or not.
constexpr bool operator==(ratio a, ratio b) noexcept {
    return std::uint64_t{a.up} * b.down == std::uint64_t{b.up} * a.down;
}


/// Whether two ratios are different fractions.
constexpr bool operator!=(ratio a, ratio b) noexcept {
    return !(a == b);
}


/// Whether `a` is the smaller fraction.
constexpr bool operator<(ratio a, ratio b) noexcept {
    return std::uint64_t{a.up} * b.down < std::uint64_t{b.up} * a.down;
}


/// Whether `a` is the larger fraction.
constexpr bool operator>(ratio a, ratio b) noexcept {
    return b < a;
}


/// Whether `a` is no larger than `b`.
constexpr bool operator<=(ratio a, ratio b) noexcept {
    return !(b < a);
}


/// Whether `a` is no smaller than `b`.
constexpr bool operator>=(ratio a, ratio b) noexcept {
    return !(a < b);
}


/// a + b, reduced.
constexpr ratio operator+(ratio a, ratio b) noexcept {
    return detail::reduce64(std::uint64_t{a.up} * b.down + std::uint64_t{b.up} * a.down,
                            std::uint64_t{a.down} * b.down);
}


/// a - b, reduced; it must not be below zero.
constexpr ratio operator-(ratio a, ratio b) noexcept {
    detail::check_audit(!(a < b), check::invariant);
    return detail::reduce64(std::uint64_t{a.up} * b.down - std::uint64_t{b.up} * a.down,
                            std::uint64_t{a.down} * b.down);
}


/// a x b, reduced.
constexpr ratio operator*(ratio a, ratio b) noexcept {
    return detail::reduce64(std::uint64_t{a.up} * b.up, std::uint64_t{a.down} * b.down);
}


/// A ratio as a type, for a template argument: C++17 takes no class there, so a template
/// that is given a ratio, such as a stage's rate, is given a `ratio_t`. Like `std::ratio`,
/// its value is reduced, and two spellings of one fraction are two types whose `type` is the
/// same.
template <std::uint32_t Up, std::uint32_t Down>
struct ratio_t {
    static_assert(Down != 0, "catenae: a ratio_t's denominator is never 0");

    static constexpr ratio         value = reduce(ratio{Up, Down}); ///< Up/Down, reduced
    static constexpr std::uint32_t up    = value.up;                ///< the reduced numerator
    static constexpr std::uint32_t down  = value.down;              ///< the reduced denominator
    using type                           = ratio_t<up, down>;       ///< the reduced spelling
};


CATENAE_END_NAMESPACE

#endif // CATENAE_RATIO_H
