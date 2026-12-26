// Copyright 2026 Timothy Place
//
// A steady reached by the type of the stage it holds, where that stage has a name: a name hides the
// type of what it is on, inside a steady as in a chain. The name finds the steady.
// @relation(CAT-STEADY-007, CAT-NAMED-002, CAT-CHAIN-016, scope=line)
// Expect: catenae: stage<T>\(\): this chain has no stage of type T, none named T, and no emit, overlay, steady or tap

#include "catenae/chain.h"
#include "catenae/gain.h"
#include "catenae/named.h"
#include "catenae/steady.h"

using gain_t = catenae::gain<float, 2>;
struct first;

const void* found() noexcept;


const void* found() noexcept {
    static constexpr auto k_chain = catenae::chain(catenae::steady(catenae::name<first>(gain_t{0.5f, 0})));
#ifdef CATENAE_CF_CONTROL
    return &k_chain.stage<first>();
#else
    return &k_chain.stage<gain_t>();
#endif
}
