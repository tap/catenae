// Copyright 2026 Timothy Place
//
// A canceller whose core is neither the Kalman filter's nor NLMS's.
// @relation(CAT-CANCELLER-017, scope=line)
// Expect: a canceller's core is the Kalman filter's or NLMS's

#include "catenae/canceller.h"

namespace cf {

    struct rls {};

#ifdef CATENAE_CF_CONTROL
    using core = catenae::nlms;
#else
    using core = rls;
#endif

    static_assert(sizeof(catenae::canceller<float, 1, 1, 64, 2, core>) > 0, "the type is formed");

} // namespace cf
