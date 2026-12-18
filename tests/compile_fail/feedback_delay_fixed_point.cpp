// Copyright 2026 Timothy Place
//
// A feedback delay in fixed point, which is a later part's.
// @relation(CAT-FEEDBACK-DELAY-001, scope=line)
// Expect: a feedback delay is in float or double

#include "catenae/feedback_delay.h"
#include "catenae/gain.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using sample = float;
#else
    using sample = catenae::q31;
#endif

    static_assert(sizeof(catenae::feedback_delay<sample, 1, catenae::delay_read::hermite, catenae::gain<sample, 1>>)
                      > 0,
                  "the type is formed");

} // namespace cf
