// Copyright 2026 Timothy Place
//
// An agc whose block is no frame.
// @relation(CAT-AGC-029, scope=line)
// Expect: block is at least one frame

#include "catenae/agc.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_block = 1;
#else
    constexpr std::size_t k_block = 0;
#endif

    static_assert(sizeof(catenae::agc<float, 1, catenae::unweighted, k_block>) > 0, "the type is formed");

} // namespace cf
