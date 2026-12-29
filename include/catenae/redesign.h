/// @file redesign.h
/// @brief `redesign`: how a stage takes a new design while it runs, by a step or by a ramp.
///
/// A design is set between calls (`set_design()`), and what the audio path does next is the
/// stage's. Some stages are written both ways, so that a context whose design never moves pays
/// nothing for one whose design does. Such a stage takes this enumeration as a value template
/// argument, and the two forms are two types. `redesign::steps` is the static form: the next frame
/// runs the new design over the memory the old one left, so the output steps, and how loud its
/// click is stands among that stage's limits. Its state is its filters' memory and nothing else, and
/// its design knows nothing of a ramp. `redesign::ramps` is the moving form: its design is the
/// static form's with `ramp_frames` beside it, always written, 0 for a jump, and it moves to a new
/// design over that many frames; at rest it is the static form. A ramp that is running is in no
/// tail and in no latency, which are the design's alone, so a chain flushes for the same count of
/// frames whichever form it holds. There is no third form, and no default here: a stage that takes
/// the argument states its own.
///
/// | Contract  |                                                                                           |
/// |-----------|-------------------------------------------------------------------------------------------|
/// | `steps`   | the static form: a new design runs from the next frame, over the memory the old one left  |
/// | `ramps`   | the moving form: a new design is reached over the `ramp_frames` its design holds          |
/// | Used as   | a value template argument of the stage: two forms, two types                              |
/// | Default   | none here; a stage states its own                                                         |
/// | Size      | an unsigned byte; `redesign{}` is `steps`                                                 |
/// | Not       | a setting of a stage that runs: a stage's form is its type's                              |
///
/// Its requirement, @reqref{CAT-REDESIGN-001}, is in `requirements/redesign.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_REDESIGN_H
#define CATENAE_REDESIGN_H

#include <cstdint>

#include "catenae/namespace.h"

CATENAE_BEGIN_NAMESPACE


/// How a stage written both ways takes a design set between its calls.
enum class redesign : std::uint8_t {
    steps, ///< the static form: from the next frame, over the memory the old design left
    ramps, ///< the moving form: over the frames its design holds, the static form at rest
};


CATENAE_END_NAMESPACE

#endif // CATENAE_REDESIGN_H
