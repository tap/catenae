// Copyright 2026 Timothy Place
//
// A feedback delay in a format it does not take: Q7.24, a control's.
// @relation(CAT-FEEDBACK-DELAY-001, scope=line)
// Expect: a feedback delay is in float, double, q15, q31 or Q4\.27

#include "catenae/feedback_delay.h"
#include "catenae/gain.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using sample = catenae::q31;
#else
    using sample = catenae::q7_24;
#endif

    static_assert(sizeof(catenae::feedback_delay<sample, 1, catenae::delay_read::hermite, catenae::gain<sample, 1>>)
                      > 0,
                  "the type is formed");

} // namespace cf
