// Copyright 2026 Timothy Place
//
// A chain with a control on a pull side: a pull has no frames of the caller's for a control
// to line up with.
// @relation(CAT-FED-BY-006, CAT-CONTROL-008, scope=line)
// Expect: catenae: fed_by<> carries no control

#include "catenae/fed_by.h"
#include "catenae/gain.h"
#include "catenae_fixtures/controlled.h"

#ifdef CATENAE_CF_CONTROL
constexpr auto k_chain = catenae::chain(catenae::gain<float, 1>{0.5f, 0});
#else
constexpr auto k_chain = catenae::gain<float, 1>{0.5f, 0} | catenae_fixtures::swept<1>{};
#endif

static_assert(sizeof(catenae::fed_by_state<decltype(k_chain)>) != 0, "the pull side's state is formed");
