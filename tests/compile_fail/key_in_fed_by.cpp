// Copyright 2026 Timothy Place
//
// A keyed chain on a pull side: a pull has no frames of the caller's for a key to line up with.
// @relation(CAT-CONTROL-016, scope=line)
// Expect: catenae: fed_by<> carries no key

#include "catenae/fed_by.h"
#include "catenae/gain.h"
#include "catenae_fixtures/keyed.h"

#ifdef CATENAE_CF_CONTROL
constexpr auto k_chain = catenae::chain(catenae::gain<float, 1>{0.5f, 0});
#else
constexpr auto k_chain = catenae::gain<float, 1>{0.5f, 0} | catenae_fixtures::added<float, 1, 1>{};
#endif

static_assert(sizeof(catenae::fed_by_state<decltype(k_chain)>) != 0, "the pull side's state is formed");
