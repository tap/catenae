// Copyright 2026 Timothy Place
//
// A stage with a backing that declares rests_at_zero: an empty line is written at reset.
// @relation(CAT-STAGE-025, scope=line)
// Expect: catenae: a stage with a backing has neither reset\(state&\) nor rests_at_zero: its reset takes the backing

#ifndef CATENAE_CF_CONTROL
#define CF_RESTS_AT_ZERO
#endif
#include "catenae/chain.h"
#include "cf_backing.h"

constexpr auto k_chain = catenae::chain(cf::backed_stage{});
static_assert(sizeof(k_chain) != 0, "the chain is formed");
