// Copyright 2026 Timothy Place
//
// A multiband whose crossover ramps, given the static form's design between calls through the chain: the
// ramp's length would be nobody's.
// Expect: sketch: a crossover that ramps takes its ramp.s length: write \{filter, ramp_frames\}; 0 jumps
// Alone

#include "catenae/gain.h"
#include "sketch/multiband.h"

namespace cf {

    using split  = sketch::crossover<float, 2, 2>;
    using filter = split::filter_type;
    using band   = catenae::gain<float, 2>;

    void set(sketch::multiband<split, band, band>& mb, const filter& to) {
#ifdef SKETCH_CF_CONTROL
        catenae::apply_design<0>(mb, split::design_type{to, 0});
#else
        catenae::apply_design<0>(mb, to);
#endif
    }

} // namespace cf
