// Copyright 2026 Timothy Place
//
// The trusted reset with a stage's backing missing: it binds every one.
// @relation(CAT-CHAIN-031, scope=line)
// Expect: catenae: a stage of this chain takes a backing the reset does not give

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
    c.reset_backings(m.state, catenae::backing<lag_t>(line));
#else
    static_cast<void>(line);
    c.reset_backings(m.state);
#endif
}
