/// @file one_to_one.h
/// @brief `one_to_one` and `one_to_one_immediate`: what a frame-by-frame stage declares, written once.
///
/// Most stages write one frame for each frame they read, in the call that reads it, and would each
/// declare the same numbers. `one_to_one` declares them once: `rate_ratio` 1/1, `input_group` 1,
/// `max_shortfall` and `max_lead` 0, `output_quantum` 1, and the three counts, n frames out for n
/// in. `one_to_one_immediate` adds no latency and no tail: `has_exact_latency`, `exact_latency`
/// 0/1, `latency()` {0, 0}, `tail_frames()` and `practical_tail_frames()` 0, and `flush_residue()`
/// 0. A stage names the base, `class gain : public one_to_one_immediate { ... };`, so its numbers
/// are declared, not inferred, and writes the rest: its ports, its state and workspace, `run`, how
/// it rests, `is_in_place` and `is_stage`'s specialisation, and under `one_to_one` its latency and
/// its tail. A stage that names neither declares each member itself, and a member a stage declares
/// is the one read. A wrapper whose first member is itself a stage that derives from one of these
/// declares the members itself: two bases of one type cannot share an address, so deriving would
/// cost its configuration the member's alignment in bytes.
///
/// | Contract  |                                                                                                  |
/// |-----------|--------------------------------------------------------------------------------------------------|
/// | For       | the author of a stage that writes one frame for each frame it reads, in the call that reads it   |
/// | Declares  | `one_to_one`: ratio 1/1, input group 1, shortfall and lead 0, quantum 1, n frames out for n in   |
/// | Immediate | `one_to_one_immediate`: those, and latency 0 exactly, tail 0 and residue 0                       |
/// | Leaves    | its ports, state, workspace, `run`, rest and `is_in_place`; under `one_to_one`, latency and tail |
/// | Size      | both are empty, and add no byte to a configuration that derives from one                         |
/// | Limits    | a wrapper of such a stage that derives too: the base costs it the member's alignment             |
///
/// Its requirement, @reqref{CAT-STAGE-016}, and its limit, @reqref{CAT-STAGE-018}, are in
/// `requirements/one_to_one.sdoc`.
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
