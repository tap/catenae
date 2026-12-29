// Copyright 2026 Timothy Place
//
// A list of no bands.
// @relation(CAT-BANDS-013, scope=line)
// Expect: catenae: a band list has at least one band

#include "catenae/bands.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr catenae::bands<float, 1> k_list{{1000.0f}, {1.0f}};
#else
    constexpr catenae::bands<float, 0> k_list{};
#endif

} // namespace cf


static_assert(sizeof(cf::k_list) != 0, "a list");
