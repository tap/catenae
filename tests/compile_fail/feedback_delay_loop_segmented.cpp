// Copyright 2026 Timothy Place
//
// A feedback delay whose loop stage is 1:1 but segmented: a chunk's reads would not come back in the chunk.
// @relation(CAT-FEEDBACK-DELAY-012, scope=line)
// Expect: a feedback delay's loop stage is frame-synchronous

#include "catenae/feedback_delay.h"
#include "catenae/fft_fir.h"
#include "catenae/gain.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using loop = catenae::gain<float, 1>;
#else
    using loop = catenae::fft_fir<float, 1, 64>;
#endif

    static_assert(sizeof(catenae::feedback_delay<float, 1, catenae::delay_read::hermite, loop>) > 0,
                  "the type is formed");

} // namespace cf
