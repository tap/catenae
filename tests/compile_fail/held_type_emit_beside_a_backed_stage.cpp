// Copyright 2026 Timothy Place
//
// An emit with no name reached by its generator's type, where a reset's backing of that type binds
// a stage inside the chain a steady holds, one named by it. With the emit named, it is found by
// its name.
// @relation(CAT-EMIT-005, CAT-CHAIN-016, scope=line)
// Expect: catenae: stage<T>\(\): an emit, overlay, steady or tap without a name holds a T.*a backing named T is another

#include <cstddef>

#include "catenae/chain.h"
#include "catenae/emit.h"
#include "catenae/named.h"
#include "catenae/steady.h"
#include "catenae_fixtures/backed.h"
#include "catenae_fixtures/controlled.h"
#include "catenae_fixtures/stages.h"

using counter_t = catenae_fixtures::counter<2>;
using lag_t     = catenae_fixtures::lagged<float, 2>;
using region_t  = catenae_fixtures::segmented_stage<2, 32>;
struct first;

std::size_t held() noexcept;


std::size_t held() noexcept {
#ifdef CATENAE_CF_CONTROL
    const auto c = catenae::name<first>(catenae::emit{counter_t{}})
                   | catenae::steady(catenae::name<counter_t>(lag_t({4, 8})) | region_t{});
    return sizeof(c.stage<first>().generator());
#else
    const auto c = catenae::emit{counter_t{}} | catenae::steady(catenae::name<counter_t>(lag_t({4, 8})) | region_t{});
    return sizeof(c.stage<counter_t>().generator());
#endif
}
