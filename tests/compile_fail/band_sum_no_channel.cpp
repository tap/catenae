// Copyright 2026 Timothy Place
//
// A band sum of no channel.
// @relation(CAT-BAND-SUM-005, scope=line)
// Expect: catenae: a band sum has a channel or more

#include <cstddef>

#include "catenae/band_sum.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_ch = 1;
#else
    constexpr std::size_t k_ch = 0;
#endif
    static_assert(sizeof(catenae::band_sum<float, k_ch, 4>) > 0, "the type is formed");

} // namespace cf
