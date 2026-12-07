// Copyright 2026 Timothy Place
//
// An agc whose weighting is neither unweighted nor a stage: the one message that says so, and no
// trait read of a type that is not a stage.
// @relation(CAT-AGC-026, scope=line)
// Expect: weighting is a stage over its detector_port, or unweighted

#include "catenae/agc.h"
#include "catenae/biquad.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using weighting = catenae::biquad<float, 1>;
#else
    using weighting = int;
#endif

    static_assert(sizeof(catenae::agc<float, 1, weighting>) > 0, "the type is formed");

} // namespace cf
