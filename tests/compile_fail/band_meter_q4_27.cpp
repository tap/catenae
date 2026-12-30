// Copyright 2026 Timothy Place
//
// A band meter in Q4.27, a strip's format: it reads float or double, between two converts.
// @relation(CAT-BAND-METER-001, scope=line)
// Expect: catenae: a band meter is float's or double's: in a fixed-point chain, convert to float or double
// Never: catenae: a band meter's samples are float or double
// Never: catenae: a filter bank is float's or double's
// Never: catenae: a filter bank's samples are float or double

#include "catenae/band_meter.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using sample = float;
#else
    using sample = catenae::q4_27;
#endif
    static_assert(sizeof(catenae::band_meter<sample, 2, 10>) > 0, "the type is formed");

} // namespace cf
