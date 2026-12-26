// Copyright 2026 Timothy Place
//
// A backing that names a stage the chain has two of: each takes a name.
// @relation(CAT-CHAIN-026, scope=line)
// Expect: catenae: a backing's type or name finds more than one stage of this chain that takes one: name each

#include <vector>

#include "catenae/chain.h"
#include "catenae/gain.h"
#include "catenae/named.h"
#include "catenae_fixtures/backed.h"

using lag_t = catenae_fixtures::lagged<float, 2>;

void reset_it(std::vector<float>& line) noexcept;


void reset_it(std::vector<float>& line) noexcept {
    const auto                      c = catenae::gain<float, 2>(1.0f, 0) | lag_t({4, 8});
    catenae::memory_of<decltype(c)> m{};
#ifdef CATENAE_CF_CONTROL
    struct a {};
    struct b {};
    std::vector<float>                other(line.size());
    const auto                        two = catenae::name<a>(lag_t({4, 8})) | catenae::name<b>(lag_t({4, 8}));
    catenae::memory_of<decltype(two)> n{};
    two.reset(n.state, catenae::backing<a>(line), catenae::backing<b>(other));
    c.reset(m.state, catenae::backing<lag_t>(line));
#else
    std::vector<float>                other(line.size());
    const auto                        two = lag_t({4, 8}) | lag_t({4, 8});
    catenae::memory_of<decltype(two)> n{};
    two.reset(n.state, catenae::backing<lag_t>(line), catenae::backing<lag_t>(other));
    c.reset(m.state, catenae::backing<lag_t>(line));
#endif
}
