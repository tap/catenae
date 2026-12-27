// Copyright 2026 Timothy Place

/// @file redesign.h
/// @brief What a stage does when it is given a new design while it runs: the one argument the
/// crossover and the filter bank share (the design's MB2, MB5 and MB6).
///
/// Throwaway (docs/sketches/multiband). It is a value template argument of the stage, as
/// `catenae::svf_control` and `catenae::biquad_overflow` are, so a context chooses by writing it and
/// a context that does not move pays nothing for one that does. Both forms have `design()` and
/// `set_design()`, called between calls of `run`; they differ in what the audio path does next.

#ifndef SKETCH_REDESIGN_H
#define SKETCH_REDESIGN_H

#include <cstdint>

namespace sketch {


    /// How a stage takes a design set between calls.
    enum class redesign : std::uint8_t {
        /// The static form. The stage's state is its filters' memory and nothing else: it holds no
        /// goal, no step and no count, compares nothing on a call, and rests at zero. A new design is
        /// an assignment, and the next frame runs the new words over the memory the old ones left, as
        /// `catenae::biquad` does: the output steps, and its click is a stated Limit. The form knows
        /// nothing of a ramp: its design has no `ramp_frames`.
        steps,
        /// The moving form. The stage's state also holds where its words are going and how many frames
        /// are left; its design is the static form's design and `ramp_frames`, as
        /// `catenae::ramped_biquad_design` holds a `biquad_design`, and the length is always written,
        /// 0 for a jump: what leaves it out does not compile. A new design is ramped to from the first
        /// call of at least one frame after it, each word computed from the goal and the frames left,
        /// as `catenae::svf` ramps; at rest it is the static form, bit for bit with contraction off.
        /// Its latency and tails are the design's alone, so a ramp that is running when a chain
        /// flushes is a Limit.
        ramps,
    };


} // namespace sketch

#endif // SKETCH_REDESIGN_H
