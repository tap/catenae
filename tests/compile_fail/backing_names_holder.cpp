// Copyright 2026 Timothy Place
//
// A backing that names a holder of two stages with one each: the name finds both, and which was
// meant cannot be told. A holder of one is bound by its name.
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
    const auto                        pair = catenae::name<second>(lag_t({4, 8})) | lag_t({4, 8});
    const auto                        one  = catenae::chain(catenae::name<first>(catenae::steady(lag_t({4, 8}))));
    const auto                        c    = catenae::chain(catenae::name<first>(pair));
    catenae::memory_of<decltype(one)> n{};
    catenae::memory_of<decltype(c)>   m{};
#ifdef CATENAE_CF_CONTROL
    one.reset(n, catenae::backing<first>(line));
    c.reset(m, catenae::backing<second>(line), catenae::backing<lag_t>(other));
#else
    one.reset(n, catenae::backing<first>(line));
    c.reset(m, catenae::backing<first>(other));
#endif
}
