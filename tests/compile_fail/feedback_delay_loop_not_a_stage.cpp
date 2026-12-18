// Copyright 2026 Timothy Place
//
// A feedback delay whose loop stage is no stage at all.
// @relation(CAT-FEEDBACK-DELAY-012, scope=line)
// Expect: a feedback delay's loop stage is a stage over port<S, Ch>

#include "catenae/feedback_delay.h"
#include "catenae/gain.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using loop = catenae::gain<float, 1>;
#else
    using loop = int;
#endif

    static_assert(sizeof(catenae::feedback_delay<float, 1, catenae::delay_read::hermite, loop>) > 0,
                  "the type is formed");

} // namespace cf
