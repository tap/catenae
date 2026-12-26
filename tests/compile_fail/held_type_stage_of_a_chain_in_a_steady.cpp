// Copyright 2026 Timothy Place
//
// A stage inside the chain a steady holds reached by its type: a steady answers to the type of
// what it holds, the chain, and not to the chain's stages. The chain's type finds the steady,
// whose inner() has the stage.
// @relation(CAT-STEADY-007, CAT-CHAIN-016, scope=line)
// Expect: catenae: stage<T>\(\): this chain has no stage of type T, none named T, and no emit, overlay, steady or tap

#include <type_traits>

#include "catenae/chain.h"
#include "catenae/gain.h"
#include "catenae/steady.h"
#include "catenae_fixtures/stages.h"

using gain_t   = catenae::gain<float, 2>;
using region_t = catenae_fixtures::segmented_stage<2, 32>;

const void* found() noexcept;


const void* found() noexcept {
#ifdef CATENAE_CF_CONTROL
    static constexpr auto k_inside = gain_t{0.5f, 0} | region_t{};
    static constexpr auto k_chain  = catenae::chain(catenae::steady(k_inside));
    return &k_chain.stage<std::remove_const_t<decltype(k_inside)>>().inner().stage<gain_t>();
#else
    static constexpr auto k_inside = gain_t{0.5f, 0} | region_t{};
    static constexpr auto k_chain  = catenae::chain(catenae::steady(k_inside));
    return &k_chain.stage<gain_t>();
#endif
}
