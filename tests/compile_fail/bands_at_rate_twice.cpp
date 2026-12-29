// Copyright 2026 Timothy Place
//
// at_rate() of a list that is in cycles per sample already: its centres would be divided by the
// rate twice.
// @relation(CAT-BANDS-011, scope=line)
// Expect: catenae: at_rate\(\): this list is in cycles per sample already

#include "catenae/bands.h"

namespace cf {

    constexpr auto k_octaves = *catenae::standard_bands<10>(31.5f, 16000.0f);
    constexpr auto k_at_48k  = *catenae::at_rate<float>(k_octaves, 48000);
#ifdef CATENAE_CF_CONTROL
    constexpr auto k_list = *catenae::at_rate<float>(k_octaves, 48000);
    static_assert(sizeof(k_at_48k) == sizeof(k_list), "the one list");
#else
    constexpr auto k_list = catenae::at_rate<float>(k_at_48k, 48000);
#endif

} // namespace cf


static_assert(sizeof(cf::k_list) != 0, "a list");
