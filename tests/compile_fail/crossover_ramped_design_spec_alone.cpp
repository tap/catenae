// Copyright 2026 Timothy Place
//
// The moving form's design made from a spec with no length, as a thread that makes designs would.
// @relation(CAT-CROSSOVER-DESIGN-015, scope=line)
// Expect: catenae: a crossover that ramps takes its ramp's length: write from_spec\(spec, ramp_frames\); 0 jumps

#include "catenae/crossover_design.h"

namespace cf {

    using ramped = catenae::ramped_crossover_design<float, 4>;

    inline auto make(const ramped::spec_type& spec) {
#ifdef CATENAE_CF_CONTROL
        return ramped::from_spec(spec, 480);
#else
        return ramped::from_spec(spec);
#endif
    }

} // namespace cf
