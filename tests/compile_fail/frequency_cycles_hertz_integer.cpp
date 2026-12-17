// Copyright 2026 Timothy Place
//
// A frequency written as an integer: the result is in hertz's type, and 440 over 48000 in
// integers is 0, so cycles_per_sample refuses it and says what to write.
// @relation(CAT-FREQUENCY-003, scope=line)
// Expect: catenae: cycles_per_sample\(\): hertz is a float or a double

#include "catenae/frequency.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr auto k_frequency = catenae::cycles_per_sample(440.0, 48000);
#else
    constexpr auto k_frequency = catenae::cycles_per_sample(440, 48000);
#endif

} // namespace cf


static_assert(sizeof(cf::k_frequency) != 0, "a frequency");
