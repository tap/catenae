// Copyright 2026 Timothy Place
//
// The moving form made from the static form's design, which holds no length: refused, in words.
// Expect: sketch: a crossover that ramps takes its ramp.s length: write \{filter, ramp_frames\}; 0 jumps
// Alone

#include "sketch/crossover.h"

namespace cf {

    using moving = sketch::crossover<float, 2, 4>;

    moving make(const moving::filter_type& filter) {
#ifdef SKETCH_CF_CONTROL
        return moving{filter, 0};
#else
        return moving{filter};
#endif
    }

} // namespace cf
