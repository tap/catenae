// Copyright 2026 Timothy Place
//
// A band meter with a hop one frame past the longest.
// @relation(CAT-BAND-METER-001, scope=line)
// Expect: catenae: a meter's hop is 1 to 2\^31 frames

#include "catenae/band_meter.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_hop = std::size_t{1} << 31U;
#else
    constexpr std::size_t k_hop = (std::size_t{1} << 31U) + 1;
#endif
    static_assert(sizeof(catenae::band_meter<float, 2, 10, 1, k_hop>) > 0, "the type is formed");

} // namespace cf
