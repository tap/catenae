// Copyright 2026 Timothy Place
//
// A feedback delay whose loop stage reads two channels where the line holds one.
// @relation(CAT-FEEDBACK-DELAY-012, scope=line)
// Expect: a feedback delay's loop stage reads the feedback delay's port

#include "catenae/feedback_delay.h"
#include "catenae/gain.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using loop = catenae::gain<float, 1>;
#else
    using loop = catenae::gain<float, 2>;
#endif

    static_assert(sizeof(catenae::feedback_delay<float, 1, catenae::delay_read::hermite, loop>) > 0,
                  "the type is formed");

} // namespace cf
