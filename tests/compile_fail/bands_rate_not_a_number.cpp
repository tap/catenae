// Copyright 2026 Timothy Place
//
// A rate that is not a number, here a host's settings and not the rate in them.
// @relation(CAT-BANDS-013, scope=line)
// Expect: catenae: at_rate\(\): the rate is a number of hertz

#include "catenae/bands.h"

namespace cf {

    /// What a host reports of its stream.
    struct settings {
        unsigned rate;   ///< frames a second
        unsigned frames; ///< frames a buffer
    };

    constexpr settings k_settings{48000u, 64u};
    constexpr auto     k_octaves = *catenae::standard_bands<10>(31.5f, 16000.0f);
#ifdef CATENAE_CF_CONTROL
    constexpr auto k_list = catenae::at_rate<float>(k_octaves, k_settings.rate);
#else
    constexpr auto k_list = catenae::at_rate<float>(k_octaves, k_settings);
#endif

} // namespace cf


static_assert(sizeof(cf::k_list) != 0, "a list");
