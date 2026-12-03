/// @file one_to_one.h
/// @brief `one_to_one` and `one_to_one_immediate`: what a frame-by-frame stage declares about
/// how its output arrives, written once and inherited by name.
///
/// | Contract  |                                                                                |
/// |-----------|--------------------------------------------------------------------------------|
/// | For       | the author of a stage that writes one frame for each frame it reads, in the    |
/// |           | call that reads it: `class gain : public one_to_one_immediate { ... };`        |
/// | Declares  | `one_to_one`: `rate_ratio` 1/1, `input_group` 1, `max_shortfall` 0, `max_lead` |
/// |           | 0, `output_quantum` 1, and the three counts, n frames out for n in             |
/// |           | `one_to_one_immediate`: those, with no latency and no tail:                    |
/// |           | `has_exact_latency`, `exact_latency` 0/1, `latency()` {0, 0}, `tail_frames()`  |
/// |           | and `practical_tail_frames()` 0, `flush_residue()` 0                           |
/// | Leaves    | to the stage: its ports, its state and workspace, `run`, how it rests          |
/// |           | (`reset` or `rests_at_zero`), `is_in_place`, and `is_stage`'s specialisation;  |
/// |           | and, under `one_to_one`, its latency and its tail                              |
/// | Explicit  | a stage names the base, so its numbers are declared, not inferred (D35): one   |
/// |           | that names neither declares each member itself, as before                      |
/// | Size      | both are empty, and add no byte to a configuration that derives from one       |
/// | Limits    | a stage whose first member is itself a stage that derives from one of these    |
/// |           | (a wrapper) declares the members itself: two bases of one type cannot share an |
/// |           | address, so deriving would cost the configuration its alignment in bytes       |
/// | Rationale | D35, D10; the review of ergonomics, 2026-12-03                                 |
///
/// @req{CAT-STAGE-016} A stage that derives from `one_to_one` or `one_to_one_immediate` meets
/// the stage contract with the members the base declares, read by `stage_traits` as its own; a
/// member the stage declares itself is the one read; and the base adds no byte to it.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_ONE_TO_ONE_H
#define CATENAE_ONE_TO_ONE_H

#include <cstddef>

#include "catenae/namespace.h"
#include "catenae/ratio.h"
#include "catenae/stage_traits.h"

CATENAE_BEGIN_NAMESPACE


/// How the output of a frame-by-frame stage arrives: one frame out for each frame in.
struct one_to_one {
    static constexpr ratio       rate_ratio{1, 1};    ///< 1:1
    static constexpr std::size_t input_group = 1;     ///< frame by frame
    static constexpr ratio       max_shortfall{0, 1}; ///< never behind
    static constexpr ratio       max_lead{0, 1};      ///< never ahead
    static constexpr std::size_t output_quantum = 1;  ///< a frame at a time

    /// n frames in, n out, from any state.
    template <typename State>
    static constexpr std::size_t outputs_for(const State&, std::size_t n) noexcept {
        return n;
    }

    /// k frames out need k in, from any state.
    template <typename State>
    static constexpr std::size_t frames_needed(const State&, std::size_t k) noexcept {
        return k;
    }

    /// n, from any state.
    static constexpr std::size_t max_outputs_for(std::size_t n) noexcept {
        return n;
    }
};


/// A frame-by-frame stage with no latency and no tail: each frame out answers the frame
/// in, and silence in is silence out at once.
struct one_to_one_immediate : one_to_one {
    static constexpr bool  has_exact_latency = true; ///< it has one, and it is none
    static constexpr ratio exact_latency{0, 1};      ///< none

    /// None.
    static constexpr stage_latency latency() noexcept {
        return {0.0f, 0.0f};
    }

    /// None.
    static constexpr std::size_t tail_frames() noexcept {
        return 0;
    }

    /// None.
    static constexpr std::size_t practical_tail_frames() noexcept {
        return 0;
    }

    /// None.
    static constexpr float flush_residue() noexcept {
        return 0.0f;
    }
};


CATENAE_END_NAMESPACE

#endif // CATENAE_ONE_TO_ONE_H
