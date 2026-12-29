// Copyright 2026 Timothy Place
//
// The static form made from the moving form's design, which holds a ramp's length: refused, in words.
// Expect: sketch: the static form takes no ramp: a crossover that ramps is redesign::ramps
// Alone

#include "sketch/band_sum.h"
#include "sketch/crossover.h"

namespace cf {

    using filter = sketch::crossover_design<float, 4, 4>;
    using ramped = sketch::ramped_crossover_design<float, 4, 4>;
    using fixed  = sketch::crossover<float, 2, 4, 4, sketch::redesign::steps>;

    fixed make(const ramped& design) {
#ifdef SKETCH_CF_CONTROL
        return fixed{design.filter};
#else
        return fixed{design};
#endif
    }

} // namespace cf
