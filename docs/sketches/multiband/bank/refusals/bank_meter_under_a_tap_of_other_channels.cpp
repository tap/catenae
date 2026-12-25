// Copyright 2026 Timothy Place

// A stereo band meter under a tap of one channel.
// Expect: a tap's channel count is its analyzer's port's

#include "catenae/tap.h"
#include "sketch/band_meter.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_channels = 2;
#else
    constexpr std::size_t k_channels = 1;
#endif

    static_assert(sizeof(catenae::tap<k_channels, sketch::band_meter<float, 2, 10>>) > 0, "the type is formed");

} // namespace cf
