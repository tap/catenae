// Copyright 2026 Timothy Place
//
// A steady of a stage beside a steady of a stage with a backing that is named by the first's type:
// a reset's backing of that type is the second's, and a lookup would find both. With the first
// named, the type is the second's to each.
// @relation(CAT-STEADY-007, CAT-CHAIN-016, scope=line)
// Expect: catenae: stage<T>\(\): this chain has more than one stage of type T, named T, or holding a T

#include <cstddef>

#include "catenae/chain.h"
#include "catenae/gain.h"
#include "catenae/named.h"
#include "catenae/steady.h"
#include "catenae_fixtures/backed.h"

using gain_t = catenae::gain<float, 2>;
using lag_t  = catenae_fixtures::lagged<float, 2>;
struct first;

std::size_t line() noexcept;


std::size_t line() noexcept {
#ifdef CATENAE_CF_CONTROL
    const auto c =
        catenae::steady(catenae::name<gain_t>(lag_t({4, 8}))) | catenae::name<first>(catenae::steady(gain_t{0.5f, 0}));
#else
    const auto c = catenae::steady(catenae::name<gain_t>(lag_t({4, 8}))) | catenae::steady(gain_t{0.5f, 0});
#endif
    return c.stage<gain_t>().inner().backing_size();
}
