// Copyright 2026 Timothy Place
//
// A backing given to a chain whose stages take none.
// @relation(CAT-CHAIN-026, scope=line)
// Expect: catenae: this chain takes no backing

#include <vector>

#include "catenae/chain.h"
#include "catenae/gain.h"
#include "catenae_fixtures/backed.h"

using lag_t = catenae_fixtures::lagged<float, 2>;

void reset_it(std::vector<float>& line) noexcept;


void reset_it(std::vector<float>& line) noexcept {
    const auto                      c = catenae::gain<float, 2>(1.0f, 0) | lag_t({4, 8});
    catenae::memory_of<decltype(c)> m{};
#ifdef CATENAE_CF_CONTROL
    const auto                      g = catenae::chain(catenae::gain<float, 2>(1.0f, 0));
    catenae::memory_of<decltype(g)> n{};
    g.reset(n.state);
    c.reset(m.state, catenae::backing<lag_t>(line));
#else
    const auto                      g = catenae::chain(catenae::gain<float, 2>(1.0f, 0));
    catenae::memory_of<decltype(g)> n{};
    g.reset(n.state, catenae::backing<lag_t>(line));
    c.reset(m.state, catenae::backing<lag_t>(line));
#endif
}
