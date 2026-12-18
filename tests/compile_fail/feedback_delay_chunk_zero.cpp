// Copyright 2026 Timothy Place
//
// A feedback delay whose chunk is no frame.
// @relation(CAT-FEEDBACK-DELAY-001, scope=line)
// Expect: a feedback delay's chunk is at least one frame

#include "catenae/feedback_delay.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_chunk = 1;
#else
    constexpr std::size_t k_chunk = 0;
#endif

    static_assert(
        sizeof(catenae::feedback_delay<float, 1, catenae::delay_read::hermite, catenae::dc_blocker<float, 1>, k_chunk>)
            > 0,
        "the type is formed");

} // namespace cf
