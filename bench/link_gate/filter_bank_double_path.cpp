/// @file filter_bank_double_path.cpp
/// @brief Link the audio path of a `double` filter bank in both forms and of a band meter, and no designer.
//
// Copyright 2026 Timothy Place
//
// filter_bank_audio_path.cpp's three in `double`. On a target whose unit has none they link software
// double, as `double` there must; that they call no function of the maths library is what
// CAT-FILTER-BANK-024 and CAT-BAND-METER-011 say of this format too, and scripts/link_gate.py --maths
// asks it alone.

#include <array>

#include "catenae/band_meter.h"
#include "catenae/filter_bank.h"

namespace {

    using fixed  = catenae::filter_bank<double, 1, 10, 1, catenae::redesign::steps>;
    using moving = catenae::filter_bank<double, 1, 10, 3, catenae::redesign::ramps>;
    using meter  = catenae::band_meter<double, 1, 10, 1>;

    void all(const fixed& at_rest, fixed::state& rest_state, const moving& ramped, moving::state& ramped_state,
             const meter& levels, meter::state& levels_state, const std::array<double, 64>& in,
             std::array<double, 640>& out) noexcept {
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
