// Copyright 2026 Timothy Place
//
// Ends written as integers: a list's type is its first end's, and a list of integers holds no centre.
// @relation(CAT-BANDS-013, scope=line)
// Expect: catenae: a band list is in float or double

#include "catenae/bands.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr auto k_list = catenae::spaced_bands<4>(100.0, 8000);
#else
    constexpr auto k_list = catenae::spaced_bands<4>(100, 8000);
#endif

} // namespace cf


static_assert(sizeof(cf::k_list) != 0, "a list");
