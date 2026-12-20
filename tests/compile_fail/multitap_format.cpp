// Copyright 2026 Timothy Place
//
// A multitap in a format it does not take yet: q31, its fixed point a later part's.
// @relation(CAT-MULTITAP-003, scope=line)
// Expect: a multitap is in float or double

#include "catenae/multitap.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using sample = double;
#else
    using sample = catenae::q31;
#endif

    static_assert(sizeof(catenae::multitap<sample, 1, 4>) > 0, "the type is formed");

} // namespace cf
