// Copyright 2026 Timothy Place
//
// The moving form's design made from a spec alone, as a designer off the audio thread makes one.
// Expect: sketch: a crossover that ramps takes its ramp.s length: write from_spec\(spec, ramp_frames\); 0 jumps
// Alone

#include "sketch/crossover.h"

namespace cf {

    using ramped = sketch::ramped_crossover_design<float, 4>;

    auto make(const ramped::spec_type& spec) {
#ifdef SKETCH_CF_CONTROL
        return ramped::from_spec(spec, 480);
#else
        return ramped::from_spec(spec);
#endif
    }

} // namespace cf
