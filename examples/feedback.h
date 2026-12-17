/// @file feedback.h
/// @brief The feedback example's loop (guide: Feedback): a microphone and the loudspeaker it feeds
/// in one room, the canceller on the speech cascade under its howl guard, and the residual at the
/// system's gain as the forward path, at 48 kHz in hops of 64 frames.
//
// Copyright 2026 Timothy Place
//
// The canceller's design is feedback_tables.h's, so nothing here runs a designer: an image of this
// loop links no software double. At 48 kHz a hop of 64 frames is 1.33 ms; the delay of 95 frames
// past it is 2 ms.

#ifndef CATENAE_EXAMPLES_FEEDBACK_H
#define CATENAE_EXAMPLES_FEEDBACK_H

#include <cstdint>

#include "catenae/chain.h"
#include "catenae/feedback_loop.h"
#include "catenae/mix.h"
#include "feedback_tables.h"

namespace example {

    /// The forward path: of the canceller's reference, residual and estimate, the residual at the
    /// system's gain, the one feed. What a real system puts here, its equalizer, its delay and a
    /// shifter that decorrelates, joins it with `|`.
    using forward_t = catenae::mix<float, 3, 1>;

    /// The forward path at `gain`, the residual's weight.
    constexpr forward_t forward_at(float gain) noexcept {
        return forward_t{catenae::mix_design<float, 3, 1>{{0.0f, gain, 0.0f}, 0u}};
    }

    /// The loop around the canceller and the forward path, its delay at most 512 frames past a hop.
    using loop_t = catenae::feedback_loop<feedback_canceller, forward_t, 512>;

    // ANCHOR: loop
    /// The delay past a hop: the room's round trip, 192 frames or 4 ms from the loudspeaker to the
    /// microphone, less the hop and a margin of 33 frames.
    inline constexpr std::uint32_t loop_delay = 95;

    /// The loop, closed, at unity gain: its canceller's design carries the loop period, the hop, the
    /// delay and the forward path's latency, which the guard's detector reads.
    inline constexpr auto feedback = catenae::chain(
        loop_t{loop_t::design_type{loop_delay, true},
               feedback_canceller{feedback_design.with_loop_period(64u + loop_delay)}, forward_at(1.0f)});
    using feedback_t = decltype(feedback);
    // ANCHOR_END: loop

    static_assert(feedback_t::rate_ratio == catenae::ratio{1, 1});
    static_assert(catenae::stage_traits<feedback_t>::input_port::values_per_frame == 1);
    static_assert(catenae::stage_traits<feedback_t>::output_port::values_per_frame == 1);

} // namespace example

#endif // CATENAE_EXAMPLES_FEEDBACK_H
