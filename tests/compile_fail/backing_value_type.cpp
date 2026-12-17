// Copyright 2026 Timothy Place
//
// A backing of doubles for a stage whose backing_value is float.
// @relation(CAT-CHAIN-026, scope=line)
// Expect: catenae: a backing's values are its stage's backing_value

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
    std::vector<double> wide(line.size());
    c.reset(m.state, catenae::backing<lag_t>(wide));
#endif
}
