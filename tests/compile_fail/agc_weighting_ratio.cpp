// Copyright 2026 Timothy Place
//
// An agc whose weighting changes the rate: a frame in would not have one weighted frame.
// @relation(CAT-AGC-028, scope=file)
// Expect: weighting is 1:1

#include "catenae/agc.h"
#include "catenae/biquad.h"
#include "catenae/resample.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using weighting = catenae::biquad<float, 1>;
#else
    using weighting = catenae::up2<float, 1>;
#endif

    static_assert(sizeof(catenae::agc<float, 1, weighting>) > 0, "the type is formed");

} // namespace cf
