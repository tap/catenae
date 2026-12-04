// Copyright 2026 Timothy Place
//
// A delay of no frames: a delay is from 1 to 2^32 - 1 frames, so 1 compiles and 0 does not.
// @relation(CAT-DELAY-003, scope=file)
// Expect: catenae: a delay is from 1 to 2\^32 - 1 frames

#include <cstddef>

#include "catenae/delay.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_frames = 1;
#else
    constexpr std::size_t k_frames = 0;
#endif
    static_assert(catenae::delay<float, 2, k_frames>::has_exact_latency, "the type is formed");

} // namespace cf
