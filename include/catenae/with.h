/// @file with.h
/// @brief `with`: a copy of an aggregate with one member replaced, what a `with_<member>()` returns.
///
/// A spec is an aggregate of numbers, and C++17 has no designated initialisers, so each member has
/// a setter that names it: `biquad_spec{}.with_frequency(0.01).with_q(0.7071)`. A setter
/// returns a copy and leaves its object alone, so a chain of them is one constant expression and a
/// spec built that way is still a constant. `with(spec, &Spec::member, value)` is that copy, and a
/// setter is one line of it: the library's specs and designs write theirs so, and the author of a
/// stage outside the library writes its own the same way.
///
/// | Contract  |                                                                                     |
/// |-----------|-------------------------------------------------------------------------------------|
/// | For       | the author of a spec or of a design that is an aggregate, inside the library or not |
/// | Call      | `with(spec, &Spec::member, value)`: `spec` with `member` replaced by `value`        |
/// | Value     | of the member's type, which alone names it: converted as a setter's argument is     |
/// | Leaves    | every other member as it was, and the object it was called on                       |
/// | Evaluated | in a constant expression or at run time; it cannot fail                             |
///
/// Its requirements, @reqref{CAT-WITH-001} and @reqref{CAT-WITH-002}, are in `requirements/with.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_WITH_H
#define CATENAE_WITH_H

#include "catenae/namespace.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// `T` where deduction does not reach it, so the member alone names the value's type.
    template <typename T>
    struct with_value {
        using type = T;
    };

} // namespace detail


/// `spec` with `member` replaced by `value`, every other member as it was; `value` converts to the
/// member's type as the argument of the `with_<member>()` it backs does. `spec` is taken by
/// reference and copied once: taken by value it would be copied in and out, and GCC for Arm keeps
/// both copies of a spec of more than a few words wherever a setter runs at run time.
template <typename Spec, typename T>
constexpr Spec with(const Spec& spec, T Spec::*member, typename detail::with_value<T>::type value) noexcept {
    Spec copy    = spec;
    copy.*member = value;
    return copy;
}


CATENAE_END_NAMESPACE

#endif // CATENAE_WITH_H
