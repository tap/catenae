// Copyright 2026 Timothy Place
//
// A residual suppressor whose analysis segment passes its window's table.
// @relation(CAT-RESIDUAL-SUPPRESSOR-012, scope=line)
// Expect: a residual suppressor's analysis segment is at most 8192 frames

#include "catenae/residual_suppressor.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_hops = 4;
#else
    constexpr std::size_t k_hops = 16;
#endif

    static_assert(sizeof(catenae::residual_suppressor<float, 1, 1, 1024, k_hops>) > 0, "the type is formed");

} // namespace cf
