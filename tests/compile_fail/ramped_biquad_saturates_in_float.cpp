// Copyright 2026 Timothy Place
//
// ramped_biquad in double asked to saturate: a floating section has no word to clamp to, so the
// stage refuses the option, as biquad does.
// @relation(CAT-RAMPED-BIQUAD-017, scope=line)
// Expect: catenae: a float or double biquad has no word to saturate

#include "catenae/ramped_biquad.h"

#ifdef CATENAE_CF_CONTROL
static_assert(
    catenae::stage_traits<catenae::ramped_biquad<catenae::q15, 2, 1, catenae::biquad_overflow::saturates>>::opted_in,
    "q15");
#else
static_assert(
    catenae::stage_traits<catenae::ramped_biquad<double, 2, 1, catenae::biquad_overflow::saturates>>::opted_in,
    "double");
#endif
