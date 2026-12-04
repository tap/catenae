// Copyright 2026 Timothy Place
//
// A junction written into a chain's type.
// @relation(CAT-CHAIN-001, scope=line)
// Expect: catenae: a junction is never inside a chain

#define CF_OPT_IN
#include "catenae/gain.h"
#include "cf_junction.h"

#ifdef CATENAE_CF_CONTROL
static_assert(catenae::chain<catenae::gain<float, 1>>::input_group == 1, "a chain of a stage");
#else
static_assert(catenae::chain<catenae::gain<float, 1>, cf::junction>::input_group == 1, "a chain of a junction");
#endif
