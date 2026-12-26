// Copyright 2026 Timothy Place
//
// A steady with a name reached by the type of what it holds, which the name hides. With no name on
// it, the type finds it.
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
#ifdef CATENAE_CF_CONTROL
    static constexpr auto k_chain = catenae::chain(catenae::steady(gain_t{0.5f, 0}));
#else
    static constexpr auto k_chain = catenae::chain(catenae::name<first>(catenae::steady(gain_t{0.5f, 0})));
#endif
    return &k_chain.stage<gain_t>();
}
