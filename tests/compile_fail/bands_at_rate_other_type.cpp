// Copyright 2026 Timothy Place
//
// A list in double for a stage in q31, whose design is made in float.
// @relation(CAT-BANDS-013, scope=line)
// Expect: catenae: at_rate\(\): the list is in float for a stage in float or fixed point

#include "catenae/bands.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr auto k_list = catenae::at_rate<catenae::q31>(*catenae::standard_bands<10>(31.5f, 16000.0f), 48000);
#else
    constexpr auto k_list = catenae::at_rate<catenae::q31>(*catenae::standard_bands<10>(31.5, 16000.0), 48000);
#endif

} // namespace cf


static_assert(sizeof(cf::k_list) != 0, "a list");
