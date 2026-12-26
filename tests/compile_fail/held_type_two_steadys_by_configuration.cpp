// Copyright 2026 Timothy Place
//
// Two steadys with no name, each around a stage of one type, reached by that type: it finds both.
// With one of them named, it finds the other.
// @relation(CAT-STEADY-007, CAT-CHAIN-016, scope=line)
// Expect: catenae: stage<T>\(\): this chain has more than one stage of type T, named T, or holding a T

#include "catenae/chain.h"
#include "catenae/gain.h"
#include "catenae/named.h"
#include "catenae/steady.h"

using gain_t = catenae::gain<float, 2>;
struct first;

const void* found() noexcept;


const void* found() noexcept {
#ifdef CATENAE_CF_CONTROL
    static constexpr auto k_chain =
        catenae::steady(gain_t{0.5f, 0}) | catenae::name<first>(catenae::steady(gain_t{0.5f, 0}));
#else
    static constexpr auto k_chain = catenae::steady(gain_t{0.5f, 0}) | catenae::steady(gain_t{0.5f, 0});
#endif
    return &k_chain.stage<gain_t>();
}
