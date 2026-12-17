// Copyright 2026 Timothy Place
//
// A backing that names a stage of the chain that takes none.
// @relation(CAT-CHAIN-026, scope=line)
// Expect: catenae: a backing names no stage of this chain that takes one: it names the stage by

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
    c.reset(m.state, catenae::backing<lag_t>(line));
#else
    c.reset(m.state, catenae::backing<lag_t>(line), catenae::backing<catenae::gain<float, 2>>(line));
#endif
}
