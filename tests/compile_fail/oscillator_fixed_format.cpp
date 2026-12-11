// Copyright 2026 Timothy Place
//
// An oscillator in a fixed format, which is reached through convert until the fixed-point part.
// @relation(CAT-OSCILLATOR-019, scope=line)
// Expect: catenae: an oscillator is float or double

#include <cstdint>

#include "catenae/oscillator.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using sample = float;
#else
    using sample = std::int32_t;
#endif
    using oscillator = catenae::oscillator<sample, 1>;

} // namespace cf


static_assert(sizeof(cf::oscillator) > 0, "an oscillator of a floating format");
