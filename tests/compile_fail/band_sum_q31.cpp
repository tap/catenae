// Copyright 2026 Timothy Place
//
// A band sum in q31: the bands it would add are not made in a fixed-point format.
// @relation(CAT-BAND-SUM-005, scope=line)
// Expect: catenae: a band sum is float's or double's: in a fixed-point chain, convert to float or double before the
// bands and back after their sum Never: a band sum's samples are float or double

#include "catenae/band_sum.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using sample = float;
#else
    using sample = catenae::q31;
#endif
    static_assert(sizeof(catenae::band_sum<sample, 2, 4>) > 0, "the type is formed");

} // namespace cf
