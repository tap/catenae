// Copyright 2026 Timothy Place
//
// The moving form made from the static form's design, which holds no length.
// @relation(CAT-CROSSOVER-DESIGN-015, scope=line)
// Expect: catenae: a crossover that ramps takes its ramp's length: write \{filter, ramp_frames\}; 0 jumps

#include "catenae/crossover.h"

namespace cf {

    using moving = catenae::crossover<float, 2, 4>;

    inline moving make(const moving::filter_type& filter) {
#ifdef CATENAE_CF_CONTROL
        return moving{filter, 0};
#else
        return moving{filter};
#endif
    }

} // namespace cf
