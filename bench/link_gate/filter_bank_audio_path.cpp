/// @file filter_bank_audio_path.cpp
/// @brief Link the audio path of a `float` filter bank in both forms and of a band meter, and no designer.
//
// Copyright 2026 Timothy Place
//
// 64 frames through a static bank of ten bands and a moving one of three sections a band, whose `run`
// holds the ramp too, and a band meter over the static one's bands. CAT-FILTER-BANK-024 and
// CAT-BAND-METER-011 say that none of them calls a function of the maths library, and an image of them
// alone shows it.

#include <array>

#include "catenae/band_meter.h"
#include "catenae/filter_bank.h"

namespace {

    using fixed  = catenae::filter_bank<float, 1, 10, 1, catenae::redesign::steps>;
    using moving = catenae::filter_bank<float, 1, 10, 3, catenae::redesign::ramps>;
    using meter  = catenae::band_meter<float, 1, 10, 1>;

    void all(const fixed& at_rest, fixed::state& rest_state, const moving& ramped, moving::state& ramped_state,
             const meter& levels, meter::state& levels_state, const std::array<float, 64>& in,
             std::array<float, 640>& out) noexcept {
        catenae::no_workspace none{};
        at_rest.run(rest_state, none, in, out);
        ramped.run(ramped_state, none, in, out);
        levels.analyze(levels_state, in);
    }

} // namespace


int main() {
    // Keep the three reachable through link-time garbage collection even on bare metal.
    auto* volatile path = &all;
    return path == nullptr ? 1 : 0;
}
