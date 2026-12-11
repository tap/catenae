// Copyright 2026 Timothy Place
//
// An oscillator whose set of controls names a bit that is neither the frequency nor sync.
// @relation(CAT-OSCILLATOR-019, scope=line)
// Expect: catenae: an oscillator's controls are oscillator_control::frequency and oscillator_control::sync

#include "catenae/oscillator.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr auto k_set = catenae::oscillator_control::sync;
#else
    constexpr auto k_set = static_cast<catenae::oscillator_control>(4);
#endif
    using oscillator = catenae::oscillator<float, 1, k_set>;

} // namespace cf


static_assert(sizeof(cf::oscillator) > 0, "an oscillator of known controls");
