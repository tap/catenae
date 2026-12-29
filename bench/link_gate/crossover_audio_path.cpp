/// @file crossover_audio_path.cpp
/// @brief Link the audio path of a `float` crossover in both forms, and no designer.
//
// Copyright 2026 Timothy Place
//
// 64 stereo frames through a static crossover of order 4 and a moving one of order 8, whose `run`
// holds the ramp too. CAT-CROSSOVER-030 says that neither calls a function of the maths library, and
// an image of them alone shows it: the crossover's probe links some, for its designer.

#include <array>

#include "catenae/crossover.h"

namespace {

    using fixed  = catenae::crossover<float, 2, 4, 4, catenae::redesign::steps>;
    using moving = catenae::crossover<float, 2, 4, 8, catenae::redesign::ramps>;

    void both(const fixed& at_rest, fixed::state& rest_state, const moving& ramped, moving::state& ramped_state,
              const std::array<float, 128>& in, std::array<float, 512>& out) noexcept {
        catenae::no_workspace none{};
        at_rest.run(rest_state, none, in, out);
        ramped.run(ramped_state, none, in, out);
    }

} // namespace


int main() {
    // Keep both forms reachable through link-time garbage collection even on bare metal.
    auto* volatile path = &both;
    return path == nullptr ? 1 : 0;
}
