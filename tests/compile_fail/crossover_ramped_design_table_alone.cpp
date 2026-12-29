// Copyright 2026 Timothy Place
//
// The moving form's design as a constant from a table that says no length.
// @relation(CAT-CROSSOVER-DESIGN-015, scope=line)
// Expect: catenae: a crossover that ramps takes its ramp's length: write from_table\(g, numbers, ramp_frames\); 0 jumps

#include "catenae/crossover_design.h"

namespace cf {

    using ramped = catenae::ramped_crossover_design<float, 2>;

    constexpr catenae::svf_numbers k_numbers{4.0f, 0.5f, 100, 50, 0.0f};
#ifdef CATENAE_CF_CONTROL
    constexpr ramped k_design = ramped::from_table({0.0655f}, k_numbers, 0);
#else
    constexpr ramped k_design = ramped::from_table({0.0655f}, k_numbers);
#endif

} // namespace cf


static_assert(cf::k_design.ramp_frames == 0, "a jump, as written");
