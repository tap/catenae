// Copyright 2026 Timothy Place
//
// The latency ahead of a stage asked for by its type, in a chain of that stage and a steady with
// no name that holds another. With the steady named, it is the stage's.
// @relation(CAT-STEADY-007, CAT-CHAIN-023, scope=line)
// Expect: catenae: latency_before<T>\(\): T is the type or the name of one stage.*steady or tap.*holder a name

#include "catenae/chain.h"
#include "catenae/gain.h"
#include "catenae/named.h"
#include "catenae/steady.h"

using gain_t = catenae::gain<float, 2>;
struct first;

float ahead() noexcept;


float ahead() noexcept {
#ifdef CATENAE_CF_CONTROL
    static constexpr auto k_chain = gain_t{0.5f, 0} | catenae::name<first>(catenae::steady(gain_t{0.5f, 0}));
#else
    static constexpr auto k_chain = gain_t{0.5f, 0} | catenae::steady(gain_t{0.5f, 0});
#endif
    return k_chain.latency_before<gain_t>().nominal;
}
