// Copyright 2026 Timothy Place
//
// The moving form's design as `{filter}`, which an aggregate would take and give a length of 0.
// Expect: sketch: a crossover that ramps takes its ramp.s length: write \{filter, ramp_frames\}; 0 jumps
// Alone

#include "sketch/crossover.h"

namespace cf {

    using ramped = sketch::ramped_crossover_design<float, 4>;

    ramped make(const ramped::filter_type& filter) {
#ifdef SKETCH_CF_CONTROL
        return {filter, 0};
#else
        return {filter};
#endif
    }

} // namespace cf
