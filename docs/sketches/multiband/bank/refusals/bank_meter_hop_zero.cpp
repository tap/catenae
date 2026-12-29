// Copyright 2026 Timothy Place

// A band meter whose hop is no frame.
// Expect: a meter's hop is 1 to 2\^31 frames

#include "sketch/band_meter.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_hop = 1;
#else
    constexpr std::size_t k_hop = 0;
#endif

    static_assert(sizeof(sketch::band_meter<float, 2, 10, 1, k_hop>) > 0, "the type is formed");

} // namespace cf
