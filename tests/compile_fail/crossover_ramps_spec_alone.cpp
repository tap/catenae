// Copyright 2026 Timothy Place
//
// The moving form made from a spec with no length: what a reader of the static form writes first.
// @relation(CAT-CROSSOVER-DESIGN-015, scope=line)
// Expect: catenae: a crossover that ramps takes its ramp's length: write from_spec\(spec, ramp_frames\); 0 jumps

#include "catenae/crossover.h"

namespace cf {

    using moving = catenae::crossover<float, 2, 4>;

    inline auto make(const moving::spec_type& spec) {
#ifdef CATENAE_CF_CONTROL
        return moving::from_spec(spec, 0);
#else
        return moving::from_spec(spec);
#endif
    }

} // namespace cf
