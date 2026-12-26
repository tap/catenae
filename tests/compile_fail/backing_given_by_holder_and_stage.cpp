// Copyright 2026 Timothy Place
//
// One backing given twice, by the name of its holder and by the type of its stage. Either alone
// binds it.
// @relation(CAT-CHAIN-026, CAT-NAMED-005, scope=line)
// Expect: catenae: a backing is given twice

#include <vector>

#include "catenae/chain.h"
#include "catenae/named.h"
#include "catenae/steady.h"
#include "catenae_fixtures/backed.h"

using lag_t = catenae_fixtures::lagged<float, 2>;
struct first;

void reset_it(std::vector<float>& line, std::vector<float>& other) noexcept;


void reset_it(std::vector<float>& line, std::vector<float>& other) noexcept {
    const auto                      c = catenae::chain(catenae::name<first>(catenae::steady(lag_t({4, 8}))));
    catenae::memory_of<decltype(c)> m{};
#ifdef CATENAE_CF_CONTROL
    c.reset(m, catenae::backing<first>(line));
    c.reset(m, catenae::backing<lag_t>(other));
#else
    c.reset(m, catenae::backing<first>(line), catenae::backing<lag_t>(other));
#endif
}
