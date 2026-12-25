// Copyright 2026 Timothy Place
//
// A fixed-point crossover in the static form.
// Expect: sketch: a crossover is float.s or double.s
// Alone

#include "sketch/band_sum.h"
#include "sketch/crossover.h"

namespace cf {

#ifdef SKETCH_CF_CONTROL
    using sample = float;
#else
    using sample = catenae::q31;
#endif
    static_assert(sizeof(sketch::crossover<sample, 2, 4, 4, sketch::redesign::steps>) > 0);

} // namespace cf
