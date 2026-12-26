// Copyright 2026 Timothy Place
//
// One name on a steady and on the stage with a backing that another steady holds: a reset's
// backing of that name is the second's, and a lookup would find both. With another name inside,
// each finds one.
// @relation(CAT-STEADY-007, CAT-CHAIN-016, scope=line)
// Expect: catenae: stage<T>\(\): T is the type or the name of one stage.*steady or tap.*the holder a name

#include "catenae/chain.h"
#include "catenae/gain.h"
#include "catenae/named.h"
#include "catenae/steady.h"
#include "catenae_fixtures/backed.h"

using gain_t = catenae::gain<float, 2>;
using lag_t  = catenae_fixtures::lagged<float, 2>;
struct first;
struct second;

float level() noexcept;


float level() noexcept {
#ifdef CATENAE_CF_CONTROL
    const auto c =
        catenae::name<first>(catenae::steady(gain_t{0.5f, 0})) | catenae::steady(catenae::name<second>(lag_t({4, 8})));
#else
    const auto c =
        catenae::name<first>(catenae::steady(gain_t{0.5f, 0})) | catenae::steady(catenae::name<first>(lag_t({4, 8})));
#endif
    return c.stage<first>().inner().design().level;
}
