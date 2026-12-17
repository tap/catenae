// Copyright 2026 Timothy Place
//
// half_wave_decorrelator in a fixed format: q31.
// @relation(CAT-HALF-WAVE-DECORRELATOR-003, scope=line)
// Expect: catenae: half_wave_decorrelator takes float or double

#include "catenae/half_wave_decorrelator.h"

#ifdef CATENAE_CF_CONTROL
static_assert(catenae::stage_traits<catenae::half_wave_decorrelator<double, 2>>::opted_in, "double");
#else
static_assert(catenae::stage_traits<catenae::half_wave_decorrelator<catenae::q31, 2>>::opted_in, "q31");
#endif
