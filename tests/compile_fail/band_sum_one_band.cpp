// Copyright 2026 Timothy Place
//
// A band sum of one band, which adds nothing.
// @relation(CAT-BAND-SUM-005, scope=line)
// Expect: catenae: a band sum has two bands or more

#include <cstddef>

#include "catenae/band_sum.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_bands = 2;
#else
    constexpr std::size_t k_bands = 1;
#endif
    static_assert(sizeof(catenae::band_sum<float, 2, k_bands>) > 0, "the type is formed");

} // namespace cf
