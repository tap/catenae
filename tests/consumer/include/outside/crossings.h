/// @file crossings.h
/// @brief `crossings`: the outside library's analyzer, the changes of sign in each hop.
//
// Copyright 2026 Timothy Place
//
// What an analyzer written on catenae needs and finds public: the analyzer contract through
// catenae/analyzer_traits.h, and a tap that puts it in a chain. It rests by its own reset, so that
// the generic tests' garbage has something to spoil.

#ifndef CATENAE_TESTS_CONSUMER_INCLUDE_OUTSIDE_CROSSINGS_H
#define CATENAE_TESTS_CONSUMER_INCLUDE_OUTSIDE_CROSSINGS_H

#include <array>

#include "catenae/analyzer_traits.h"
#include "catenae/stage.h"
#include "outside/names.h"
#include "outside/namespace.h"

OUTSIDE_BEGIN_NAMESPACE


/// How many times each channel went from below 0 to 0 or above, or back, in the last `Hop` frames;
/// a reset leaves a channel above.
template <std::size_t Ch, std::size_t Hop>
class crossings {
    static_assert(Ch >= 1, "outside: crossings takes one channel or more");

  public:
    using input_port                           = catenae::port<float, Ch>;
    using result_type                          = std::array<std::uint32_t, Ch>;
    static constexpr std::size_t hop_frames    = Hop;
    static constexpr std::size_t window_frames = Hop;

    struct state {
        std::array<std::uint32_t, Ch> below;   ///< whether each channel's last sample was below 0
        result_type                   running; ///< the hop so far
        result_type                   latest;  ///< the latest result
        std::uint32_t                 frames;  ///< frames into the hop
        std::uint32_t                 ready;   ///< results since reset, wrapping
    };

    void reset(state& st) const noexcept {
        st.below   = {};
        st.running = {};
        st.latest  = {};
        st.frames  = 0;
        st.ready   = 0;
    }

    void analyze(state& st, catenae::span<const float> in) const noexcept {
        for (std::size_t frame = 0; frame < in.size() / Ch; ++frame) {
            for (std::size_t c = 0; c < Ch; ++c) {
                const std::uint32_t below = in[(frame * Ch) + c] < 0.0f ? 1u : 0u;
                st.running[c] += below ^ st.below[c];
                st.below[c] = below;
            }
            if (++st.frames == Hop) {
                st.latest  = st.running;
                st.running = {};
                st.frames  = 0;
                ++st.ready;
            }
        }
    }

    const result_type& result(const state& st) const noexcept {
        return st.latest;
    }

    std::uint32_t results_ready(const state& st) const noexcept {
        return st.ready;
    }
};


OUTSIDE_END_NAMESPACE


namespace catenae {

    template <std::size_t Ch, std::size_t Hop>
    struct is_analyzer<outside::crossings<Ch, Hop>> : std::true_type {};

} // namespace catenae

#endif // CATENAE_TESTS_CONSUMER_INCLUDE_OUTSIDE_CROSSINGS_H
