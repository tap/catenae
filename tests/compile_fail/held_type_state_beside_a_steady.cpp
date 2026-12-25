// Copyright 2026 Timothy Place
//
// A stage's part of a state asked for by its type, in a chain of that stage and a steady with no
// name that holds another. With the steady named, it is the stage's.
// @relation(CAT-STEADY-007, CAT-CHAIN-016, scope=line)
// Expect: catenae: stage<T>\(\): T is the type or the name of one stage.*steady or tap.*the holder a name

#include <cstddef>

#include "catenae/chain.h"
#include "catenae/gain.h"
#include "catenae/named.h"
#include "catenae/steady.h"

using gain_t = catenae::gain<float, 2>;
struct first;

std::size_t held() noexcept;


std::size_t held() noexcept {
#ifdef CATENAE_CF_CONTROL
    static constexpr auto k_chain = gain_t{0.5f, 0} | catenae::name<first>(catenae::steady(gain_t{0.5f, 0}));
#else
    static constexpr auto k_chain = gain_t{0.5f, 0} | catenae::steady(gain_t{0.5f, 0});
#endif
    catenae::memory_of<decltype(k_chain)> m{};
    return sizeof(k_chain.stage_state<gain_t>(m.state));
}
