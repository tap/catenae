// Copyright 2026 Timothy Place
//
// A stage's type, in a chain of that stage and a steady with no name that holds another: the type
// would find both, so the lookup is refused and neither is preferred. With the steady named, the
// type finds the stage.
// @relation(CAT-STEADY-007, CAT-CHAIN-016, scope=line)
// Expect: catenae: stage<T>\(\): T is the type or the name of one stage.*steady or tap.*the holder a name

#include "catenae/chain.h"
#include "catenae/gain.h"
#include "catenae/named.h"
#include "catenae/steady.h"

using gain_t = catenae::gain<float, 2>;
struct first;

const void* found() noexcept;


const void* found() noexcept {
#ifdef CATENAE_CF_CONTROL
    static constexpr auto k_chain = gain_t{0.5f, 0} | catenae::name<first>(catenae::steady(gain_t{0.5f, 0}));
#else
    static constexpr auto k_chain = gain_t{0.5f, 0} | catenae::steady(gain_t{0.5f, 0});
#endif
    return &k_chain.stage<gain_t>();
}
