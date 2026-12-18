// A stage of the reader's own: an amplifier whose level is a control, one value a frame.
// What a synthesiser calls a VCA. It is silent until a control says otherwise.
#pragma once

#include "catenae/stage.h"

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

    std::size_t run_held(state& st, workspace&, catenae::span<const float> in, catenae::span<float> out) const noexcept {
        for (std::size_t i = 0; i < in.size(); ++i) {
            out[i] = in[i] * st.level;
        }
        return in.size() / Ch;
    }
};

template <std::size_t Ch>
struct catenae::is_stage<vca<Ch>> : std::true_type {};
