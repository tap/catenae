// Copyright 2026 Timothy Place
//
// A time constant in q31, a level's word: it is a number of frames.
// @relation(CAT-BAND-METER-005, scope=line)
// Expect: catenae: a time constant is a float's or a double's frames

#include "catenae/band_meter.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using real = float;
#else
    using real = catenae::q31;
#endif
    constexpr auto frames = catenae::time_weighting_fast<real>(48000);
    static_assert(sizeof(frames) > 0, "the call is made");

} // namespace cf
