// Copyright 2026 Timothy Place
//
// A q31 agc whose weighting does not run in place: the copy is made first and the weighting runs
// over it, in one block. The control is the same weighting in Q4.27, whose input is the copy.
// @relation(CAT-AGC-054, scope=line)
// Expect: in q15 and q31 an agc's weighting runs in place

#include "catenae/agc.h"
#include "catenae/mix.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using sample = catenae::q4_27;
#else
    using sample = catenae::q31;
#endif

    static_assert(sizeof(catenae::agc<sample, 2, catenae::mix<catenae::q4_27, 2, 2>>) > 0, "the type is formed");

} // namespace cf
