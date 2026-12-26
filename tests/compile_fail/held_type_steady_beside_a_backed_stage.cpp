// Copyright 2026 Timothy Place
//
// A steady reached by its configuration's type, where a reset's backing of that type binds a stage
// inside the chain another steady holds, one named by it. With the first steady named, it is found
// by its name.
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

float level() noexcept;


float level() noexcept {
#ifdef CATENAE_CF_CONTROL
    const auto c = catenae::steady(catenae::name<gain_t>(lag_t({4, 8})) | region_t{})
                   | catenae::name<first>(catenae::steady(gain_t{0.5f, 0}));
    return c.stage<first>().inner().design().level;
#else
    const auto c =
        catenae::steady(catenae::name<gain_t>(lag_t({4, 8})) | region_t{}) | catenae::steady(gain_t{0.5f, 0});
    return c.stage<gain_t>().inner().design().level;
#endif
}
