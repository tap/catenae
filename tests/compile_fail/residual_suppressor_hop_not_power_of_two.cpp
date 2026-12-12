// Copyright 2026 Timothy Place
//
// A residual suppressor whose hop is not a power of two.
// @relation(CAT-RESIDUAL-SUPPRESSOR-012, scope=line)
// Expect: a residual suppressor's hop is a power of two from 16 to 2048

#include "catenae/residual_suppressor.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_hop = 128;
#else
    constexpr std::size_t k_hop = 96;
#endif

    static_assert(sizeof(catenae::residual_suppressor<float, 1, 1, k_hop, 4>) > 0, "the type is formed");

} // namespace cf
