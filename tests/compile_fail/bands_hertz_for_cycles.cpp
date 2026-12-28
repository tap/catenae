// Copyright 2026 Timothy Place
//
// A list in hertz given where a design takes one in cycles per sample: the unit is in the type, so
// the call is refused where it is written and not at run time.
// @relation(CAT-BANDS-011, scope=line)
// Expect: could not convert|no (known|viable) conversion|cannot convert|invalid initialization of reference

#include "catenae/bands.h"

namespace cf {

    /// Stands for a designer: it takes centres in cycles per sample.
    constexpr float lowest(const catenae::normalized_bands<float, 10>& list) noexcept {
        return list.centre[0];
    }

    constexpr auto k_octaves = *catenae::standard_bands<10>(31.5f, 16000.0f);
#ifdef CATENAE_CF_CONTROL
    constexpr float k_list = lowest(*catenae::at_rate<float>(k_octaves, 48000));
#else
    constexpr float k_list = lowest(k_octaves);
#endif

} // namespace cf


static_assert(sizeof(cf::k_list) != 0, "a list");
