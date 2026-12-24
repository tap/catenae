// Copyright 2026 Timothy Place
//
// A multitap in a format it does not take: q7_24, a control's of octaves.
// @relation(CAT-MULTITAP-003, scope=line)
// Expect: a multitap is in float, double, q15, q31 or Q4.27

#include "catenae/multitap.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using sample = catenae::q4_27;
#else
    using sample = catenae::q7_24;
#endif

    static_assert(sizeof(catenae::multitap<sample, 1, 4>) > 0, "the type is formed");

} // namespace cf
