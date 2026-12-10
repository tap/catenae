// Copyright 2026 Timothy Place
//
// A canceller whose block is not a power of two.
// @relation(CAT-CANCELLER-017, scope=line)
// Expect: a canceller's block is a power of two from 16 to 2048

#include "catenae/canceller.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_block = 128;
#else
    constexpr std::size_t k_block = 100;
#endif

    static_assert(sizeof(catenae::canceller<float, 1, 1, k_block, 4>) > 0, "the type is formed");

} // namespace cf
