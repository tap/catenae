/// @file with.h
/// @brief `with`: a copy of an aggregate with one member replaced, what a `with_<member>()` returns.
///
/// A spec is an aggregate of numbers, and C++17 has no designated initialisers, so each member has
/// a setter that names it: `compressor_spec{}.with_threshold_db(-18.0).with_ratio(4.0)`. A setter
/// returns a copy and leaves its object alone, so a chain of them is one constant expression and a
/// spec built that way is still a constant. `with(spec, &Spec::member, value)` is that copy, and a
/// setter is one line of it: the library's specs and designs write theirs so, and the author of a
/// stage outside the library writes its own the same way.
///
/// | Contract  |                                                                                     |
/// |-----------|-------------------------------------------------------------------------------------|
/// | For       | the author of a spec or of a design that is an aggregate, inside the library or not |
/// | Call      | `with(spec, &Spec::member, value)`: `spec` with `member` replaced by `value`        |
/// | Leaves    | every other member as it was, and the object it was called on                       |
/// | Evaluated | in a constant expression or at run time; it cannot fail                             |
///
/// Its requirement, @reqref{CAT-WITH-001}, is in `requirements/with.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_WITH_H
#define CATENAE_WITH_H

#include "catenae/namespace.h"

CATENAE_BEGIN_NAMESPACE


/// `spec` with `member` replaced by `value`, every other member as it was.
template <typename Spec, typename T>
constexpr Spec with(Spec spec, T Spec::*member, T value) noexcept {
    spec.*member = value;
    return spec;
}


CATENAE_END_NAMESPACE

#endif // CATENAE_WITH_H
