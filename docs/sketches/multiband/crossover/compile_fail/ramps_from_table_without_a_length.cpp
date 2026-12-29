// Copyright 2026 Timothy Place
//
// The moving form's design made as a constant from a table that says no length: it would jump, unsaid.
// Expect: sketch: a crossover that ramps takes its ramp.s length: write from_table\(g, numbers, ramp_frames\); 0 jumps
// Alone

#include "sketch/crossover.h"

namespace cf {

    using ramped = sketch::ramped_crossover_design<float, 2>;

#ifdef SKETCH_CF_CONTROL
    constexpr ramped rom = ramped::from_table({0.0655f}, {4.0f, 0.5f, 100, 50, 0.0f}, 480);

    static_assert(rom.ramp_frames == 480, "the length written");
#else
    constexpr ramped rom = ramped::from_table({0.0655f}, {4.0f, 0.5f, 100, 50, 0.0f});
#endif

} // namespace cf
