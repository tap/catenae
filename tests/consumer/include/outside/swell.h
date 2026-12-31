/// @file swell.h
/// @brief `swell`: the outside library's stage with a key and a control, its input times both.
//
// Copyright 2026 Timothy Place
//
// What a library written on catenae needs and finds public to read a second signal and to take a
// value every frame: the key's and the control's contracts through catenae/stage.h.

#ifndef CATENAE_TESTS_CONSUMER_INCLUDE_OUTSIDE_SWELL_H
#define CATENAE_TESTS_CONSUMER_INCLUDE_OUTSIDE_SWELL_H

#include "catenae/stage.h"
#include "outside/names.h"
#include "outside/namespace.h"

OUTSIDE_BEGIN_NAMESPACE


/// y[n][c] = x[n][c] k[n] g[n], on every channel: k a mono key, silent in the held form, and g a
/// control of `unit::level` on [0, 1], its rest 1, a value outside held to the nearer end and one
/// that is not a number taken as 0.
template <std::size_t Ch>
class swell : public catenae::one_to_one_immediate {
    static_assert(Ch >= 1, "outside: swell takes one channel or more");

  public:
    using input_port  = catenae::port<float, Ch>;
    using output_port = catenae::port<float, Ch>;
    using key_port    = catenae::port<float, 1>;
    using controls    = catenae::control_list<catenae::control_port<float, catenae::unit::level>>;
    using workspace   = catenae::no_workspace;

    static constexpr bool is_in_place = true;

    /// The last frame's level.
    struct state {
        float level;
    };

    void reset(state& st) const noexcept {
        st.level = 1.0f;
    }

    std::size_t run(state& st, workspace&, catenae::span<const float> in, catenae::span<float> out,
                    catenae::span<const float> key, catenae::span<const float> level) const noexcept {
        const std::size_t frames = in.size() / Ch;
        for (std::size_t f = 0; f < frames; ++f) {
            const float g = level[f];
            st.level      = g >= 0.0f ? (g <= 1.0f ? g : 1.0f) : 0.0f;
            for (std::size_t c = 0; c < Ch; ++c) {
                out[(f * Ch) + c] = in[(f * Ch) + c] * (key[f] * st.level);
            }
        }
        return frames;
    }

    std::size_t run_held(state& st, workspace&, catenae::span<const float> in,
                         catenae::span<float> out) const noexcept {
        for (std::size_t i = 0; i < in.size(); ++i) {
            out[i] = in[i] * (0.0f * st.level);
        }
        return in.size() / Ch;
    }
};


OUTSIDE_END_NAMESPACE


namespace catenae {

    template <std::size_t Ch>
    struct is_stage<outside::swell<Ch>> : std::true_type {};

} // namespace catenae

#endif // CATENAE_TESTS_CONSUMER_INCLUDE_OUTSIDE_SWELL_H
