// Copyright 2026 Timothy Place
//
// A list in cycles per sample given where one in hertz is taken, a display's labels: the same
// refusal the other way round.
// @relation(CAT-BANDS-011, scope=line)
// Expect: could not convert|no (known|viable) conversion|cannot convert|invalid initialization of reference

#include "catenae/bands.h"

namespace cf {

    /// Stands for what writes a band's name: it takes centres in hertz.
    constexpr double lowest(const catenae::bands<double, 10>& list) noexcept {
        return list.centre[0];
    }

    constexpr auto k_octaves = *catenae::standard_bands<10>(31.5, 16000.0);
#ifdef CATENAE_CF_CONTROL
    constexpr double k_list = lowest(k_octaves);
#else
    constexpr double k_list = lowest(*catenae::at_rate<double>(k_octaves, 48000));
#endif

} // namespace cf


static_assert(sizeof(cf::k_list) != 0, "a list");
