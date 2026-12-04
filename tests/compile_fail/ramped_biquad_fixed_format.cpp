// Copyright 2026 Timothy Place
//
// ramped_biquad in q31: a fixed-point design's sections are scaled for that design alone, so a
// ramp between two of them is not offered yet, and the stage says so.
// @relation(CAT-RAMPED-BIQUAD-014, scope=file)
// Expect: catenae: ramped_biquad is float or double

#include "catenae/ramped_biquad.h"

#ifdef CATENAE_CF_CONTROL
static_assert(catenae::stage_traits<catenae::ramped_biquad<float, 2>>::opted_in, "float");
#else
static_assert(catenae::stage_traits<catenae::ramped_biquad<catenae::q31, 2>>::opted_in, "q31");
#endif
