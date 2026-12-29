// Copyright 2026 Timothy Place
//
// The static form made from the moving form's design, whose length it would drop.
// @relation(CAT-CROSSOVER-032, scope=line)
// Expect: catenae: redesign::steps takes no ramp: a crossover that ramps is redesign::ramps

#include "catenae/crossover.h"

namespace cf {

    using fixed  = catenae::crossover<float, 2, 4, 4, catenae::redesign::steps>;
    using ramped = catenae::ramped_crossover_design<float, 4>;

    inline fixed make(const ramped& design) {
#ifdef CATENAE_CF_CONTROL
        return fixed{design.filter};
#else
        return fixed{design};
#endif
    }

} // namespace cf
