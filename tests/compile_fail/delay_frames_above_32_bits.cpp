// Copyright 2026 Timothy Place
//
// A delay of 2^32 frames, one above the range, against one of 2^32 - 1: a std::size_t holds the
// first only where it is wider than 32 bits.
// Requires: CMAKE_SIZEOF_VOID_P=8
// @relation(CAT-DELAY-003, scope=line)
// Expect: catenae: a delay is from 1 to 2\^32 - 1 frames

#include <cstddef>

#include "catenae/delay.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_frames = 0xFFFFFFFFu;
#else
    constexpr std::size_t k_frames = std::size_t{0xFFFFFFFFu} + 1u;
#endif
    static_assert(catenae::delay<float, 2, k_frames>::has_exact_latency, "the type is formed");

} // namespace cf
