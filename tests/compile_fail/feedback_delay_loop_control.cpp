// Copyright 2026 Timothy Place
//
// A feedback delay whose loop stage takes a control, which nothing gives it.
// @relation(CAT-FEEDBACK-DELAY-012, scope=line)
// Expect: a feedback delay's loop stage takes no control

#include "catenae/feedback_delay.h"
#include "catenae/gain.h"
#include "catenae_fixtures/controlled.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using loop = catenae::gain<float, 1>;
#else
    using loop = catenae_fixtures::swept<1>;
#endif

    static_assert(sizeof(catenae::feedback_delay<float, 1, catenae::delay_read::hermite, loop>) > 0,
                  "the type is formed");

} // namespace cf
