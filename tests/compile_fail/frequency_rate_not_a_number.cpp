// Copyright 2026 Timothy Place
//
// A rate that is not a number, here a host's settings and not the rate in them: the rate is of
// an arithmetic type, and anything else is refused in the function's own words.
// @relation(CAT-FREQUENCY-003, scope=line)
// Expect: catenae: cycles_per_sample\(\): the rate is a number of hertz

#include "catenae/frequency.h"

namespace cf {

    /// What a host reports of its stream.
    struct settings {
        unsigned rate;   ///< frames a second
        unsigned frames; ///< frames a buffer
    };

    constexpr settings k_settings{48000u, 64u};
#ifdef CATENAE_CF_CONTROL
    constexpr auto k_frequency = catenae::cycles_per_sample(440.0, k_settings.rate);
#else
    constexpr auto k_frequency = catenae::cycles_per_sample(440.0, k_settings);
#endif

} // namespace cf


static_assert(sizeof(cf::k_frequency) != 0, "a frequency");
