// Copyright 2026 Timothy Place
//
// A named chain of two stages with a backing, reset by its own name: it finds both. Each stage's
// own type or name binds its own.
// @relation(CAT-CHAIN-026, CAT-NAMED-005, scope=line)
// Expect: catenae: a backing's type or name finds more than one stage of this chain that takes one: name each

#include <vector>

#include "catenae/chain.h"
#include "catenae/named.h"
#include "catenae_fixtures/backed.h"

using lag_t = catenae_fixtures::lagged<float, 2>;
struct first;
struct second;

void reset_it(std::vector<float>& line, std::vector<float>& other) noexcept;


void reset_it(std::vector<float>& line, std::vector<float>& other) noexcept {
    const auto                      c = catenae::name<first>(lag_t({4, 8}) | catenae::name<second>(lag_t({4, 8})));
    catenae::memory_of<decltype(c)> m{};
#ifdef CATENAE_CF_CONTROL
    c.reset(m, catenae::backing<lag_t>(line), catenae::backing<second>(other));
#else
    static_cast<void>(other);
    c.reset(m, catenae::backing<first>(line));
#endif
}
