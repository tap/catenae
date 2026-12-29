// Copyright 2026 Timothy Place
//
// The static form given the moving form's design between calls: it would step where a ramp was asked
// for.
// @relation(CAT-CROSSOVER-032, scope=line)
// Expect: catenae: redesign::steps takes no ramp: a crossover that ramps is redesign::ramps

#include "catenae/crossover.h"

namespace cf {

    using fixed  = catenae::crossover<float, 2, 4, 4, catenae::redesign::steps>;
    using ramped = catenae::ramped_crossover_design<float, 4>;

    inline void set(fixed& stage, const ramped& design) {
#ifdef CATENAE_CF_CONTROL
        stage.set_design(design.filter);
#else
        stage.set_design(design);
#endif
    }

} // namespace cf
