// Copyright 2026 Timothy Place
//
// A stage with a control behind a stage that bursts: its frames would not be the call's.
// @relation(CAT-CONTROL-005, scope=line)
// Expect: catenae: a stage that takes a control or a key follows only frame-synchronous stages of ratio 1

#include "catenae/chain.h"
#include "catenae_fixtures/controlled.h"
#include "catenae_fixtures/stages.h"

#ifdef CATENAE_CF_CONTROL
constexpr auto k_chain = catenae::chain(catenae_fixtures::swept<1>{}) | catenae_fixtures::segmented_stage<1, 16>{};
#else
constexpr auto k_chain = catenae::chain(catenae_fixtures::segmented_stage<1, 16>{}) | catenae_fixtures::swept<1>{};
#endif

static_assert(sizeof(k_chain) != 0, "the chain is formed");
