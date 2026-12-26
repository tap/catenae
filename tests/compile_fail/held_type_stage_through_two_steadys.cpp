// Copyright 2026 Timothy Place
//
// A stage inside a steady inside a steady reached by its type: the outer one answers to the type
// of the inner one and no deeper. That type finds it.
// @relation(CAT-STEADY-007, CAT-CHAIN-016, scope=line)
// Expect: catenae: stage<T>\(\): this chain has no stage of type T, none named T, and no emit, overlay, steady or tap

#include "catenae/chain.h"
#include "catenae/gain.h"
#include "catenae/steady.h"

using gain_t  = catenae::gain<float, 2>;
using inner_t = catenae::steady<gain_t>;
using outer_t = catenae::steady<inner_t>;

const void* found() noexcept;


const void* found() noexcept {
#ifdef CATENAE_CF_CONTROL
    static constexpr auto k_chain = catenae::chain(outer_t{inner_t{gain_t{0.5f, 0}}});
    return &k_chain.stage<inner_t>().inner().inner();
#else
    static constexpr auto k_chain = catenae::chain(outer_t{inner_t{gain_t{0.5f, 0}}});
    return &k_chain.stage<gain_t>();
#endif
}
