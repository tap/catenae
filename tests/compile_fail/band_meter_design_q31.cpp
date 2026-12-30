// Copyright 2026 Timothy Place
//
// A band meter's design in q31, refused as the meter is and not by its bank.
// @relation(CAT-BAND-METER-001, scope=line)
// Expect: catenae: a band meter is float's or double's: in a fixed-point chain, convert to float or double
// Never: catenae: a band meter's samples are float or double
// Never: catenae: a filter bank is float's or double's
// Never: catenae: a filter bank's samples are float or double

#include "catenae/band_meter.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using sample = double;
#else
    using sample = catenae::q31;
#endif
    static_assert(sizeof(catenae::band_meter_design<sample, 10>) > 0, "the type is formed");

} // namespace cf
