// Copyright 2026 Timothy Place
//
// A chain with a backing on a pull side, whose state the junction resets.
// @relation(CAT-CHAIN-031, scope=line)
// Expect: catenae: fed_by<> carries no backing

#include "catenae/fed_by.h"
#include "catenae/gain.h"
#include "catenae_fixtures/backed.h"

using lag_t = catenae_fixtures::lagged<float, 1>;

#ifdef CATENAE_CF_CONTROL
constexpr auto k_chain = catenae::chain(catenae::gain<float, 1>{0.5f, 0});
#else
constexpr auto k_chain = catenae::gain<float, 1>{0.5f, 0} | lag_t({4, 8});
#endif

static_assert(sizeof(catenae::fed_by_state<decltype(k_chain)>) != 0, "the pull side's state is formed");
