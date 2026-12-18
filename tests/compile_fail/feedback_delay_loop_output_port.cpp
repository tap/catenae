// Copyright 2026 Timothy Place
//
// A feedback delay whose loop stage writes double into a line of float.
// @relation(CAT-FEEDBACK-DELAY-012, scope=line)
// Expect: a feedback delay's loop stage writes the feedback delay's port

#include "catenae/convert.h"
#include "catenae/feedback_delay.h"
#include "catenae/gain.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using loop = catenae::gain<float, 1>;
#else
    using loop = catenae::convert<float, double, 1>;
#endif

    static_assert(sizeof(catenae::feedback_delay<float, 1, catenae::delay_read::hermite, loop>) > 0,
                  "the type is formed");

} // namespace cf
