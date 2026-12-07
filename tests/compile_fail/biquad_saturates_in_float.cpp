// Copyright 2026 Timothy Place
//
// biquad in float asked to saturate: a float's section has no word to clamp to, so the stage
// refuses the option, which only fixed point takes.
// @relation(CAT-BIQUAD-019, scope=line)
// Expect: catenae: a float or double biquad has no word to saturate

#include "catenae/biquad.h"

#ifdef CATENAE_CF_CONTROL
static_assert(catenae::stage_traits<catenae::biquad<catenae::q31, 2, 1, catenae::biquad_overflow::saturates>>::opted_in,
              "q31");
#else
static_assert(catenae::stage_traits<catenae::biquad<float, 2, 1, catenae::biquad_overflow::saturates>>::opted_in,
              "float");
#endif
