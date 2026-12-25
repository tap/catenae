// Copyright 2026 Timothy Place
//
// One name on a stage and on the stage that a steady with no name holds: the name would find both.
// With another name inside the steady, it finds the stage.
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
struct second;

const void* found() noexcept;


const void* found() noexcept {
#ifdef CATENAE_CF_CONTROL
    static constexpr auto k_chain =
        catenae::name<first>(gain_t{0.5f, 0}) | catenae::steady(catenae::name<second>(delay_t{}));
#else
    static constexpr auto k_chain =
        catenae::name<first>(gain_t{0.5f, 0}) | catenae::steady(catenae::name<first>(delay_t{}));
#endif
    return &k_chain.stage<first>();
}
