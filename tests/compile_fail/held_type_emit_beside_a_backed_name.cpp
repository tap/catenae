// Copyright 2026 Timothy Place
//
// An emit with no name beside a steady of a stage with a backing that is named by the emit's
// generator's type: a lookup by the type would find both. With the emit named, the type is the
// backed stage's to a lookup and to a reset.
// @relation(CAT-EMIT-005, CAT-CHAIN-016, scope=line)
// Expect: catenae: stage<T>\(\): this chain has more than one stage of type T, named T, or holding a T

#include <cstddef>

#include "catenae/chain.h"
#include "catenae/emit.h"
#include "catenae/named.h"
#include "catenae/steady.h"
#include "catenae_fixtures/backed.h"
#include "catenae_fixtures/controlled.h"

using counter_t = catenae_fixtures::counter<2>;
using lag_t     = catenae_fixtures::lagged<float, 2>;
struct first;

std::size_t line() noexcept;


std::size_t line() noexcept {
#ifdef CATENAE_CF_CONTROL
    const auto c =
        catenae::name<first>(catenae::emit{counter_t{}}) | catenae::steady(catenae::name<counter_t>(lag_t({4, 8})));
#else
    const auto c = catenae::emit{counter_t{}} | catenae::steady(catenae::name<counter_t>(lag_t({4, 8})));
#endif
    return sizeof(c.stage<counter_t>());
}
