// Copyright 2026 Timothy Place
//
// A steady reached by the name of the stage it holds, where a reset's backing of that name binds a
// stage inside the chain another steady holds: the name would be one stage to a reset and another
// to the lookup. With another name inside that chain, each finds one.
// @relation(CAT-STEADY-007, CAT-CHAIN-016, scope=line)
// Expect: catenae: stage<T>\(\): an emit, overlay, steady or tap without a name holds a T.*a backing named T is another

#include "catenae/chain.h"
#include "catenae/gain.h"
#include "catenae/named.h"
#include "catenae/steady.h"
#include "catenae_fixtures/backed.h"
#include "catenae_fixtures/stages.h"

using gain_t   = catenae::gain<float, 2>;
using lag_t    = catenae_fixtures::lagged<float, 2>;
using region_t = catenae_fixtures::segmented_stage<2, 32>;
struct first;
struct second;

float level() noexcept;


float level() noexcept {
#ifdef CATENAE_CF_CONTROL
    const auto c = catenae::steady(catenae::name<second>(lag_t({4, 8})) | region_t{})
                   | catenae::steady(catenae::name<first>(gain_t{0.5f, 0}));
#else
    const auto c = catenae::steady(catenae::name<first>(lag_t({4, 8})) | region_t{})
                   | catenae::steady(catenae::name<first>(gain_t{0.5f, 0}));
#endif
    return c.stage<first>().inner().design().level;
}
