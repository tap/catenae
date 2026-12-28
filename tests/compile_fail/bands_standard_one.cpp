// Copyright 2026 Timothy Place
//
// One band of a standard series: a count of one names no spacing.
// @relation(CAT-BANDS-013, scope=line)
// Expect: catenae: standard_bands\(\): a series has two bands or more

#include "catenae/bands.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr auto k_list = catenae::standard_bands<2>(1000.0, 2000.0);
#else
    constexpr auto k_list = catenae::standard_bands<1>(1000.0, 1000.0);
#endif

} // namespace cf


static_assert(sizeof(cf::k_list) != 0, "a list");
