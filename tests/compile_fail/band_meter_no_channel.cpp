// Copyright 2026 Timothy Place
//
// A band meter of no channel.
// @relation(CAT-BAND-METER-001, scope=line)
// Expect: catenae: a band meter has a channel or more

#include "catenae/band_meter.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_channels = 1;
#else
    constexpr std::size_t k_channels = 0;
#endif
    using meter = catenae::band_meter<float, k_channels, 10>;
    static_assert(meter::hop_frames == 480, "the type is formed");

} // namespace cf
