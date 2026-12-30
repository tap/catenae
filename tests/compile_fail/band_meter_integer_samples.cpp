// Copyright 2026 Timothy Place
//
// A band meter of int, which is no sample format.
// @relation(CAT-BAND-METER-001, scope=line)
// Expect: catenae: a band meter's samples are float or double
// Never: catenae: (a band meter is|a filter bank( is|'s samples are))

#include "catenae/band_meter.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using sample = float;
#else
    using sample = int;
#endif
    static_assert(sizeof(catenae::band_meter_design<sample, 10>) > 0, "the type is formed");

} // namespace cf
