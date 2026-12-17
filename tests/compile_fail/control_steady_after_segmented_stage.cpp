// Copyright 2026 Timothy Place
//
// A steady region whose stage with a control is after its segmented stage: the inner chain is
// formed first, and refused by the rule.
// @relation(CAT-STEADY-006, scope=line)
// Expect: catenae: a stage that takes a control or a key follows only frame-synchronous stages of ratio 1

#include "catenae/steady.h"
#include "catenae_fixtures/controlled.h"
#include "catenae_fixtures/stages.h"

#ifdef CATENAE_CF_CONTROL
constexpr auto k_config = catenae_fixtures::swept<1>{} | catenae_fixtures::segmented_stage<1, 16>{};
#else
constexpr auto k_config = catenae_fixtures::segmented_stage<1, 16>{} | catenae_fixtures::swept<1>{};
#endif
constexpr auto k_steady = catenae::steady<std::remove_const_t<decltype(k_config)>>{k_config};

static_assert(sizeof(k_steady) != 0, "the region is formed");
