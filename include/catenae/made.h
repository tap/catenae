/// @file made.h
/// @brief `made`: what a stage's `from_spec()` returns, the stage of the design its designer made or the
/// designer's status.
///
/// A design that a designer makes can fail, so `design_type::from_spec()` returns an `expected`, and a
/// caller who wants the stage would name the design's type, test the result and construct the
/// stage from it. A stage's own `from_spec()` is those three steps, the designer's arguments in and the
/// stage or the status out, and `made<Stage>(design, more...)` is the last two: the library's
/// stages write their `from_spec()` as one line of it, and the author of a stage outside the library
/// writes its own the same way. What follows the design is passed to the stage's constructor with
/// it, a stage that a design and another stage make together among them.
///
/// | Contract  |                                                                                            |
/// |-----------|--------------------------------------------------------------------------------------------|
/// | For       | the author of a stage, a generator or an analyzer whose design a designer makes            |
/// | Call      | `made<Stage>(design, more...)`, `design` an `expected<Design, status>`                     |
/// | Returns   | `expected<Stage, status>`: `Stage(*design, more...)`, or `design`'s status when it has one |
/// | Evaluated | in a constant expression or at run time, off the audio path as a designer is               |
///
/// Its requirement, @reqref{CAT-MADE-001}, is in `requirements/made.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_MADE_H
#define CATENAE_MADE_H

#include "catenae/expected.h"
#include "catenae/namespace.h"

CATENAE_BEGIN_NAMESPACE


/// `Stage{*design, more...}` when the designer made a design; its status when it did not.
template <typename Stage, typename Design, typename... More>
constexpr expected<Stage, status> made(const expected<Design, status>& design, const More&... more) noexcept {
    if (!design) {
        return unexpected(design.error());
    }
    return Stage(*design, more...);
}


CATENAE_END_NAMESPACE

#endif // CATENAE_MADE_H
