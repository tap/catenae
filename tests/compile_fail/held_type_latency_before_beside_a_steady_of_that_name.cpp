// Copyright 2026 Timothy Place
//
// The latency ahead of a stage asked for by a name that is on it and on the stage a steady with no
// name holds. With another name inside the steady, it is the stage's.
// @relation(CAT-STEADY-007, CAT-CHAIN-023, scope=line)
// Expect: catenae: latency_before<T>\(\): T is the type or the name of one stage.*steady or tap.*holder a name

#include "catenae/chain.h"
#include "catenae/delay.h"
#include "catenae/named.h"
#include "catenae/steady.h"
#include "catenae_fixtures/controlled.h"

using delay_t = catenae::delay<float, 2, 7>;
using swept_t = catenae_fixtures::swept<2>;
struct first;
struct second;

float ahead() noexcept;


float ahead() noexcept {
#ifdef CATENAE_CF_CONTROL
    static constexpr auto k_chain = catenae::name<first>(delay_t{}) | catenae::steady(catenae::name<second>(swept_t{}));
#else
    static constexpr auto k_chain = catenae::name<first>(delay_t{}) | catenae::steady(catenae::name<first>(swept_t{}));
#endif
    return k_chain.latency_before<first>().nominal;
}
