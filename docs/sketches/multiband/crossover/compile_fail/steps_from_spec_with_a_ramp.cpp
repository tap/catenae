// Copyright 2026 Timothy Place
//
// The static form asked for from a spec and a ramp's length, as the moving form is: refused, in words.
// Expect: sketch: the static form takes no ramp: a crossover that ramps is redesign::ramps
// Alone

#include "sketch/band_sum.h"
#include "sketch/crossover.h"

namespace cf {

    using fixed = sketch::crossover<float, 2, 4, 4, sketch::redesign::steps>;

    auto make(const fixed::spec_type& spec) {
#ifdef SKETCH_CF_CONTROL
        return fixed::from_spec(spec);
#else
        return fixed::from_spec(spec, 480);
#endif
    }

} // namespace cf
