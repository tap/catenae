// Copyright 2026 Timothy Place
//
// A canceller whose hop is not a power of two.
// @relation(CAT-CANCELLER-017, scope=line)
// Expect: a canceller's hop is a power of two from 16 to 2048

#include "catenae/canceller.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_hop = 128;
#else
    constexpr std::size_t k_hop = 100;
#endif

    static_assert(sizeof(catenae::canceller<float, 1, 1, k_hop, 4>) > 0, "the type is formed");

} // namespace cf
