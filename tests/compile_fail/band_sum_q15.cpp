// Copyright 2026 Timothy Place
//
// A band sum in q15, with two bands of a reader's own: it has no format to add them in but Q4.27.
// @relation(CAT-BAND-SUM-005, scope=line)
// Expect: catenae: a band sum in fixed point is Q4.27's: in a chain of q15 or q31, convert to q4_27 before the bands
// Never: catenae: a band sum's samples are float or double

#include "catenae/band_sum.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using sample = catenae::q4_27;
#else
    using sample = catenae::q15;
#endif
    static_assert(sizeof(catenae::band_sum<sample, 1, 2>) > 0, "the type is formed");

} // namespace cf
