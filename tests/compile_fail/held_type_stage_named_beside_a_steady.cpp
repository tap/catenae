// Copyright 2026 Timothy Place
//
// A stage named by the type that a steady with no name holds: the type would find one by its name
// and the other by what it holds. With the steady named, it finds the stage it names.
// @relation(CAT-STEADY-007, CAT-CHAIN-016, CAT-NAMED-002, scope=line)
// Expect: catenae: stage<T>\(\): T is the type or the name of one stage.*steady or tap.*the holder a name

#include "catenae/chain.h"
#include "catenae/delay.h"
#include "catenae/gain.h"
#include "catenae/named.h"
#include "catenae/steady.h"

using delay_t = catenae::delay<float, 2, 7>;
using gain_t  = catenae::gain<float, 2>;
struct first;

const void* found() noexcept;


const void* found() noexcept {
#ifdef CATENAE_CF_CONTROL
    static constexpr auto k_chain =
        catenae::name<gain_t>(delay_t{}) | catenae::name<first>(catenae::steady(gain_t{0.5f, 0}));
#else
    static constexpr auto k_chain = catenae::name<gain_t>(delay_t{}) | catenae::steady(gain_t{0.5f, 0});
#endif
    return &k_chain.stage<gain_t>();
}
