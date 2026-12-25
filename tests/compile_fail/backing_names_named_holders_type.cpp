// Copyright 2026 Timothy Place
//
// A backing by the whole type of a named steady, which a lookup finds it by: a holder's name
// binds, and its type does not.
// @relation(CAT-CHAIN-026, CAT-NAMED-005, scope=line)
// Expect: catenae: a backing names no stage of this chain that takes one: it names the stage by its type or its name

#include <vector>

#include "catenae/chain.h"
#include "catenae/named.h"
#include "catenae/steady.h"
#include "catenae_fixtures/backed.h"

using lag_t = catenae_fixtures::lagged<float, 2>;
struct first;
using holder_t = catenae::named<first, catenae::steady<lag_t>>;

void reset_it(std::vector<float>& line, std::vector<float>& other) noexcept;


void reset_it(std::vector<float>& line, std::vector<float>& other) noexcept {
    const auto c = catenae::chain(catenae::name<first>(catenae::steady(lag_t({4, 8}))));
    static_assert(sizeof(c.stage<holder_t>()) == sizeof(holder_t), "a lookup finds it");
    catenae::memory_of<decltype(c)> m{};
#ifdef CATENAE_CF_CONTROL
    static_cast<void>(other);
    c.reset(m, catenae::backing<first>(line));
#else
    static_cast<void>(other);
    c.reset(m, catenae::backing<holder_t>(line));
#endif
}
