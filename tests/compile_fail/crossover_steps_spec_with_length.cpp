// Copyright 2026 Timothy Place
//
// The static form made from a spec and a ramp's length, as the moving form is.
// @relation(CAT-CROSSOVER-032, scope=line)
// Expect: catenae: redesign::steps takes no ramp: a crossover that ramps is redesign::ramps

#include "catenae/crossover.h"

namespace cf {

    using fixed = catenae::crossover<float, 2, 4, 4, catenae::redesign::steps>;

    inline auto make(const fixed::spec_type& spec) {
#ifdef CATENAE_CF_CONTROL
        return fixed::from_spec(spec);
#else
        return fixed::from_spec(spec, 480);
#endif
    }

} // namespace cf
