// Copyright 2026 Timothy Place
//
// A phasor whose control is neither none nor the frequency.
// @relation(CAT-PHASOR-006, scope=line)
// Expect: catenae: a phasor's control is phasor_control::none or phasor_control::frequency

#include "catenae/phasor.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr auto k_control = catenae::phasor_control::frequency;
#else
    constexpr auto k_control = static_cast<catenae::phasor_control>(2);
#endif
    using phasor = catenae::phasor<float, k_control>;

} // namespace cf


static_assert(sizeof(cf::phasor) > 0, "a phasor of a known control");
