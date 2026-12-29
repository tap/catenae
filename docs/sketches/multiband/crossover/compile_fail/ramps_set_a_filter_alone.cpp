// Copyright 2026 Timothy Place
//
// The moving form given the static form's design between calls: the length would be nobody's.
// Expect: sketch: a crossover that ramps takes its ramp.s length: write \{filter, ramp_frames\}; 0 jumps
// Alone

#include "sketch/crossover.h"

namespace cf {

    using moving = sketch::crossover<float, 2, 4>;

    void set(moving& stage, const moving::filter_type& filter) {
#ifdef SKETCH_CF_CONTROL
        stage.set_design(stage.design().with_filter(filter));
#else
        stage.set_design(filter);
#endif
    }

} // namespace cf
