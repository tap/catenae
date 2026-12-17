// Copyright 2026 Timothy Place
//
// A keyed stage behind a stage that bursts: its frames would not be the call's.
// @relation(CAT-CONTROL-005, scope=line)
// Expect: catenae: a stage that takes a control or a key follows only frame-synchronous stages of ratio 1

#include "catenae/chain.h"
#include "catenae_fixtures/keyed.h"
#include "catenae_fixtures/stages.h"

using added_t = catenae_fixtures::added<float, 1, 1>;
#ifdef CATENAE_CF_CONTROL
constexpr auto k_chain = catenae::chain(added_t{}) | catenae_fixtures::segmented_stage<1, 16>{};
#else
constexpr auto k_chain = catenae::chain(catenae_fixtures::segmented_stage<1, 16>{}) | added_t{};
#endif

static_assert(sizeof(k_chain) != 0, "the chain is formed");
