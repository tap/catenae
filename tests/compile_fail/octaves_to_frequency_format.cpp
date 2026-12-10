// Copyright 2026 Timothy Place
//
// octaves_to_frequency of q31: octaves in fixed point are Q7.24, and no other format is a control
// of them.
// @relation(CAT-OCTAVES-005, scope=line)
// Expect: catenae: octaves_to_frequency takes float, double or q7_24

#include "catenae/octaves_to_frequency.h"

#ifdef CATENAE_CF_CONTROL
static_assert(catenae::stage_traits<catenae::octaves_to_frequency<catenae::q7_24>>::opted_in, "Q7.24");
#else
static_assert(catenae::stage_traits<catenae::octaves_to_frequency<catenae::q31>>::opted_in, "q31");
#endif
