// Copyright 2026 Timothy Place
//
// The moving form's design as {filter}: an aggregate would take it and make the length 0, a jump that
// nobody asked for.
// @relation(CAT-CROSSOVER-DESIGN-015, scope=line)
// Expect: catenae: a crossover that ramps takes its ramp's length: write \{filter, ramp_frames\}; 0 jumps

#include "catenae/crossover_design.h"

namespace cf {

    using ramped = catenae::ramped_crossover_design<float, 4>;

    inline ramped make(const ramped::filter_type& filter) {
#ifdef CATENAE_CF_CONTROL
        return {filter, 0};
#else
        return {filter};
#endif
    }

} // namespace cf
