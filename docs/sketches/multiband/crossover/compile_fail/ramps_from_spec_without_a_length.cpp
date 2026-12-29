// Copyright 2026 Timothy Place
//
// The moving form made from a spec alone: its ramp's length is always written, 0 for a jump.
// Expect: sketch: a crossover that ramps takes its ramp.s length: write from_spec\(spec, ramp_frames\); 0 jumps
// Alone

#include "sketch/crossover.h"

namespace cf {

    using moving = sketch::crossover<float, 2, 4>;

    auto make(const moving::spec_type& spec) {
#ifdef SKETCH_CF_CONTROL
        return moving::from_spec(spec, 0);
#else
        return moving::from_spec(spec);
#endif
    }

} // namespace cf
