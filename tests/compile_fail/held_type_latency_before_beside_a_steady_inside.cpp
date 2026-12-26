// Copyright 2026 Timothy Place
//
// The latency ahead of a stage with a control, asked of the chain that holds its chain: the outer
// chain asks the inner one, where the type names that stage and a steady with no name holds one.
// With the inner steady named, the outer chain has its answer.
// @relation(CAT-STEADY-007, CAT-CHAIN-023, scope=line)
// Expect: catenae: latency_before<T>\(\): T is the type or the name of one stage.*steady or tap.*holder a name

#include "catenae/chain.h"
#include "catenae/delay.h"
#include "catenae/gain.h"
#include "catenae/named.h"
#include "catenae/steady.h"
#include "catenae_fixtures/controlled.h"

using delay_t = catenae::delay<float, 2, 7>;
using gain_t  = catenae::gain<float, 2>;
using swept_t = catenae_fixtures::swept<2>;
struct first;

float ahead() noexcept;


float ahead() noexcept {
#ifdef CATENAE_CF_CONTROL
    static constexpr auto k_chain =
        delay_t{}
        | catenae::steady(catenae::name<gain_t>(swept_t{}) | catenae::name<first>(catenae::steady(gain_t{0.5f, 0})));
#else
    static constexpr auto k_chain =
        delay_t{} | catenae::steady(catenae::name<gain_t>(swept_t{}) | catenae::steady(gain_t{0.5f, 0}));
#endif
    return k_chain.latency_before<gain_t>().nominal;
}
