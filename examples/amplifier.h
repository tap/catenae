/// @file amplifier.h
/// @brief A stage with a control, written outside the library (guide: Writing a controlled stage):
/// an amplifier whose level is a control.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_EXAMPLES_AMPLIFIER_H
#define CATENAE_EXAMPLES_AMPLIFIER_H

#include "catenae/stage.h"

namespace example {

    // ANCHOR: card
    /// An amplifier whose level is a control: y[n] = g[n] x[n] on every channel.
    ///
    /// The level g[n] is the control's value at frame n, a linear factor, taken once a frame and
    /// applied to every channel of that frame: what a voltage-controlled amplifier does in an
    /// analogue synthesiser, and a tremolo when the control is a slow tone. It never amplifies: a
    /// control above 1 is 1, one below 0 is 0, and one that is not a number is 0, silence. Before
    /// any frame it rests at 1, and its held form carries on at the level of the last frame. It
    /// asks nothing of its caller beyond the stage and control contracts.
    ///
    /// | Contract   |                                                                             |
    /// |------------|-----------------------------------------------------------------------------|
    /// | Ports      | `port<float, Ch>` in and out; a control of `unit::level`                    |
    /// | Ratio      | 1:1, in place, input group 1 (frame-synchronous: no trail, no lead)         |
    /// | Configured | by nothing                                                                  |
    /// | State      | the last frame's level; at rest 1, by `reset`, not zero                     |
    /// | Workspace  | none                                                                        |
    /// | Latency    | exactly 0: the control acts on the frame it is given for                    |
    /// | Tail       | 0 frames; no residue                                                        |
    /// | Controls   | the level on [0, 1], clamped, 0 for not a number; `run_held` holds the last |
    /// | Formats    | `float`                                                                     |
    /// | Limits     | a step in the control steps the output; a NaN or inf in spoils its frame    |
    // ANCHOR_END: card
    // ANCHOR: stage
    template <std::size_t Ch>
    class amplifier : public catenae::one_to_one_immediate {
      public:
        // The ports, and the control: one value a frame, a level, for every channel. The base
        // declares how the output arrives, and no latency and no tail.
        using input_port  = catenae::port<float, Ch>;
        using output_port = catenae::port<float, Ch>;
        using controls    = catenae::control_list<catenae::control_port<float, catenae::unit::level>>;

        static constexpr bool is_in_place = true;

        // What one instance remembers: the level the last frame had, which the held form
        // carries on at. Its rest is 1, not zero, so the stage writes reset.
        struct state {
            float level;
        };

        using workspace = catenae::no_workspace;

        void reset(state& st) const noexcept {
            st.level = 1.0f;
        }

        // The level a control's value gives: [0, 1], and 0 for a value that is not a number,
        // which fails both comparisons.
        static float clamp(float c) noexcept {
            return c >= 0.0f ? (c <= 1.0f ? c : 1.0f) : 0.0f;
        }

        // The work, each frame at its control's value: the level is derived once a frame and
        // applied to every channel.
        std::size_t run(state& st, workspace&, catenae::span<const float> in, catenae::span<float> out,
                        catenae::span<const float> level) const noexcept {
            const std::size_t frames = in.size() / Ch;
            for (std::size_t frame = 0; frame < frames; ++frame) {
                st.level = clamp(level[frame]);
                apply(st.level, in, out, frame);
            }
            return frames;
        }

        // The work with the control held: every frame at the last frame's level, or at rest.
        std::size_t run_held(state& st, workspace&, catenae::span<const float> in,
                             catenae::span<float> out) const noexcept {
            const std::size_t frames = in.size() / Ch;
            for (std::size_t frame = 0; frame < frames; ++frame) {
                apply(st.level, in, out, frame);
            }
            return frames;
        }

      private:
        static void apply(float g, catenae::span<const float> in, catenae::span<float> out,
                          std::size_t frame) noexcept {
            for (std::size_t c = 0; c < Ch; ++c) {
                out[frame * Ch + c] = in[frame * Ch + c] * g;
            }
        }
    };

    // ANCHOR_END: stage

} // namespace example


// ANCHOR: opt_in
namespace catenae {

    template <std::size_t Ch>
    struct is_stage<example::amplifier<Ch>> : std::true_type {};

} // namespace catenae


// ANCHOR_END: opt_in

#endif // CATENAE_EXAMPLES_AMPLIFIER_H
