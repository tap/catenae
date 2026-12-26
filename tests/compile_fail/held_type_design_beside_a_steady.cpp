// Copyright 2026 Timothy Place
//
// A design given by a stage's type, in a chain of that stage and a steady with no name that holds
// another: which of the two would take it cannot be told, so it is refused. With the steady named,
// the stage takes it.
// @relation(CAT-STEADY-007, CAT-CHAIN-020, scope=line)
// Expect: catenae: stage<T>\(\): T is the type or the name of one stage.*steady or tap.*the holder a name

#include "catenae/chain.h"
#include "catenae/gain.h"
#include "catenae/named.h"
#include "catenae/steady.h"

using gain_t = catenae::gain<float, 2>;
struct first;

float level() noexcept;


float level() noexcept {
#ifdef CATENAE_CF_CONTROL
    auto strip = gain_t{0.5f, 0} | catenae::name<first>(catenae::steady(gain_t{0.5f, 0}));
#else
    auto strip = gain_t{0.5f, 0} | catenae::steady(gain_t{0.5f, 0});
#endif
    catenae::apply_design<gain_t>(strip, gain_t::design_type{0.25f, 0});
    return strip.stage<0>().design().level;
}
