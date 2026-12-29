// Copyright 2026 Timothy Place
//
// The static form given the moving form's design between calls: its set_design takes the static design alone.
// Expect: sketch: the static form takes no ramp: a crossover that ramps is redesign::ramps
// Alone

#include "sketch/band_sum.h"
#include "sketch/crossover.h"

namespace cf {

    using ramped = sketch::ramped_crossover_design<float, 4, 4>;
    using fixed  = sketch::crossover<float, 2, 4, 4, sketch::redesign::steps>;

    void set(fixed& stage, const ramped& design) {
#ifdef SKETCH_CF_CONTROL
        stage.set_design(design.filter);
#else
        stage.set_design(design);
#endif
    }

} // namespace cf
