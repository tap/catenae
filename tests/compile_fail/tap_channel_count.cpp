// Copyright 2026 Timothy Place
//
// A tap of two channels over a meter of one: a tap's channel count is its analyzer's port's.
// @relation(CAT-TAP-003, scope=file)
// Expect: catenae: a tap's channel count is its analyzer's port's

#include "catenae/peak_meter.h"
#include "catenae/tap.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_channels = 1;
#else
    constexpr std::size_t k_channels = 2;
#endif
    using tap_t = catenae::tap<k_channels, catenae::peak_meter<float, 1, 64>>;

} // namespace cf


static_assert(catenae::stage_traits<cf::tap_t>::opted_in, "a stage");
