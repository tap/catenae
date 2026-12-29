// Copyright 2026 Timothy Place
//
// One band from one end to the other.
// @relation(CAT-BANDS-013, scope=line)
// Expect: catenae: spaced_bands\(\): two bands or more

#include "catenae/bands.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr auto k_list = catenae::spaced_bands<2>(100.0, 8000.0);
#else
    constexpr auto k_list = catenae::spaced_bands<1>(100.0, 8000.0);
#endif

} // namespace cf


static_assert(sizeof(cf::k_list) != 0, "a list");
