// Copyright 2026 Timothy Place
//
// One centre without its Q: it has no neighbour, so no spacing to take a Q from.
// @relation(CAT-BANDS-013, scope=line)
// Expect: catenae: explicit_bands\(centres\): two bands or more

#include <array>

#include "catenae/bands.h"

namespace cf {

    constexpr std::array<double, 1> k_one{1000.0};
#ifdef CATENAE_CF_CONTROL
    constexpr auto k_list = catenae::explicit_bands(k_one, k_one);
#else
    constexpr auto k_list = catenae::explicit_bands(k_one);
#endif

} // namespace cf


static_assert(sizeof(cf::k_list) != 0, "a list");
