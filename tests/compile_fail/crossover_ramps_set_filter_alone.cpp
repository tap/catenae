// Copyright 2026 Timothy Place
//
// The moving form given the static form's design between calls: neither the length it had nor a jump is
// taken for the caller's.
// @relation(CAT-CROSSOVER-DESIGN-015, scope=line)
// Expect: catenae: a crossover that ramps takes its ramp's length: write \{filter, ramp_frames\}; 0 jumps

#include "catenae/crossover.h"

namespace cf {

    using moving = catenae::crossover<float, 2, 4>;

    inline void set(moving& stage, const moving::filter_type& filter) {
#ifdef CATENAE_CF_CONTROL
        stage.set_design(stage.design().with_filter(filter));
#else
        stage.set_design(filter);
#endif
    }

} // namespace cf
