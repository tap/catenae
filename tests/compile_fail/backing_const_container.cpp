// Copyright 2026 Timothy Place
//
// A backing given as a const container: the stage writes its values.
// @relation(CAT-CHAIN-026, scope=line)
// Expect: catenae: a backing is written: a container that is neither const nor a temporary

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
    const std::vector<float>& fixed = line;
    c.reset(m.state, catenae::backing<lag_t>(fixed));
#endif
}
