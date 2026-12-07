// Copyright 2026 Timothy Place
//
// An agc whose weighting is named by the const type decltype gives a constant: the stage holds
// its weighting, and a held stage is named by its own type.
// @relation(CAT-AGC-025, scope=line)
// Expect: named by its own type

#include "catenae/agc.h"
#include "catenae/biquad.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using weighting = catenae::biquad<float, 1>;
#else
    using weighting = const catenae::biquad<float, 1>;
#endif

    static_assert(sizeof(catenae::agc<float, 1, weighting>) > 0, "the type is formed");

} // namespace cf
