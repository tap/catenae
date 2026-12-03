/// @file made.h
/// @brief What a stage's `make()` returns: the stage of the design its designer made, or the
/// designer's status.
// Copyright 2026 Timothy Place and the catenae contributors
//
// A design that a designer makes can fail, so `design_type::make()` returns an `expected`, and a
// caller who wants the stage would name the design's type, test the result and construct the
// stage from it. A stage's own `make()` is those three steps: the designer's arguments in, the
// stage or the status out (CAT-STAGE-017).
#ifndef CATENAE_DETAIL_MADE_H
#define CATENAE_DETAIL_MADE_H

#include "catenae/expected.h"
#include "catenae/namespace.h"

CATENAE_BEGIN_NAMESPACE

namespace detail {

    /// `Stage{*design, more...}` when the designer made a design; its status when it did not.
    template <typename Stage, typename Design, typename... More>
    constexpr expected<Stage, status> made(const expected<Design, status>& design, const More&... more) noexcept {
        if (!design) {
            return unexpected(design.error());
        }
        return Stage(*design, more...);
    }

} // namespace detail

CATENAE_END_NAMESPACE

#endif // CATENAE_DETAIL_MADE_H
