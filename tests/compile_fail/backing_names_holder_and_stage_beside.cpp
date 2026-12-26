// Copyright 2026 Timothy Place
//
// A backing whose name is on a holder of one backed stage and on another backed stage beside it:
// it finds both. With another name on that stage, each is bound by its own.
// @relation(CAT-CHAIN-026, CAT-NAMED-005, scope=line)
// Expect: catenae: a backing's type or name finds more than one stage of this chain that takes one: name each

#include <vector>

#include "catenae/chain.h"
#include "catenae/named.h"
#include "catenae/steady.h"
#include "catenae_fixtures/backed.h"

using lag_t = catenae_fixtures::lagged<float, 2>;
struct first;
struct second;

void reset_it(std::vector<float>& line, std::vector<float>& other) noexcept;


void reset_it(std::vector<float>& line, std::vector<float>& other) noexcept {
#ifdef CATENAE_CF_CONTROL
    using beside = second;
#else
    using beside = first;
#endif
    const auto c =
        catenae::name<first>(catenae::steady(lag_t({4, 8}))) | catenae::steady(catenae::name<beside>(lag_t({4, 8})));
    catenae::memory_of<decltype(c)> m{};
    c.reset(m, catenae::backing<first>(line), catenae::backing<beside>(other));
}
