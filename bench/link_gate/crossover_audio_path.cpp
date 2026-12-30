/// @file crossover_audio_path.cpp
/// @brief Link the audio path of a crossover in both forms, in `float` and in Q4.27, and no designer.
//
// Copyright 2026 Timothy Place
//
// 64 stereo frames through a static crossover of order 4 and a moving one of order 8, whose `run`
// holds the ramp too, in `float` and then in Q4.27. CAT-CROSSOVER-030 says that neither calls a
// function of the maths library, and an image of them alone shows it: the crossover's probe links
// some, for its designer.

#include <array>

#include "catenae/crossover.h"
#include "catenae/sample_format.h"

namespace {

    template <typename S>
    using fixed = catenae::crossover<S, 2, 4, 4, catenae::redesign::steps>;

    template <typename S>
    using moving = catenae::crossover<S, 2, 4, 8, catenae::redesign::ramps>;

    template <typename S>
    void both(const fixed<S>& at_rest, typename fixed<S>::state& rest_state, const moving<S>& ramped,
              typename moving<S>::state& ramped_state, const std::array<catenae::storage_t<S>, 128>& in,
              std::array<catenae::storage_t<S>, 512>& out) noexcept {
        catenae::no_workspace none{};
        at_rest.run(rest_state, none, in, out);
        ramped.run(ramped_state, none, in, out);
    }

} // namespace


int main() {
    // Keep both forms reachable through link-time garbage collection even on bare metal.
    auto* volatile in_float = &both<float>;
    auto* volatile in_fixed = &both<catenae::q4_27>;
    return in_float == nullptr || in_fixed == nullptr ? 1 : 0;
}
