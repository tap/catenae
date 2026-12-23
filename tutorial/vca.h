/// @file vca.h
/// @brief Getting started, step 5: a stage of the reader's own, an amplifier whose level is a
/// control, one value a frame: what a synthesiser calls a VCA.
//
// Copyright 2026 Timothy Place
//
// It is silent until a control says otherwise: its state rests at zero. Why each line is there is
// the guide's page Writing a controlled stage, whose amplifier this is with less said.

#ifndef CATENAE_TUTORIAL_VCA_H
#define CATENAE_TUTORIAL_VCA_H

// ANCHOR: all
#include <catenae/stage.h>

template <std::size_t Ch>
struct vca : catenae::one_to_one_immediate {
    using input_port  = catenae::port<float, Ch>;
    using output_port = catenae::port<float, Ch>;
    using controls    = catenae::control_list<catenae::control_port<float, catenae::unit::level>>;

    struct state {
        float level; // the last frame's, which a call with no control carries on at
    };
    using workspace = catenae::no_workspace;

    static constexpr bool rests_at_zero = true;
    static constexpr bool is_in_place   = true;

    // The work, each frame at its control's level.
    std::size_t run(state& st, workspace&, catenae::span<const float> in, catenae::span<float> out,
                    catenae::span<const float> level) const noexcept {
        for (std::size_t i = 0; i < level.size(); ++i) {
            st.level = level[i];
            for (std::size_t c = 0; c < Ch; ++c) {
                out[i * Ch + c] = in[i * Ch + c] * st.level;
            }
        }
        return level.size();
    }

    // The work with no control: every frame at the last frame's level.
    std::size_t run_held(state& st, workspace&, catenae::span<const float> in,
                         catenae::span<float> out) const noexcept {
        const std::size_t frames = in.size() / Ch;
        for (std::size_t i = 0; i < frames; ++i) {
            for (std::size_t c = 0; c < Ch; ++c) {
                out[i * Ch + c] = in[i * Ch + c] * st.level;
            }
        }
        return frames;
    }
};


// What tells catenae this is a stage.
namespace catenae {

    template <std::size_t Ch>
    struct is_stage<vca<Ch>> : std::true_type {};

} // namespace catenae


// ANCHOR_END: all

#endif // CATENAE_TUTORIAL_VCA_H
