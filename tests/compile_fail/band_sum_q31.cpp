// Copyright 2026 Timothy Place
//
// A band sum in q31: a sum of bands within full scale can pass it, and the format ends there.
// @relation(CAT-BAND-SUM-005, scope=line)
// Expect: catenae: a band sum in fixed point is Q4.27's: in a chain of q15 or q31, convert to q4_27 before the bands
// Never: catenae: a band sum's samples are float or double

#include "catenae/band_sum.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using sample = catenae::q4_27;
#else
    using sample = catenae::q31;
#endif
    static_assert(sizeof(catenae::band_sum<sample, 2, 4>) > 0, "the type is formed");

} // namespace cf
