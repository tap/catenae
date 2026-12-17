// Copyright 2026 Timothy Place
//
// A backing that names a holder: a name on steady<> names the holder, not the stage inside.
// @relation(CAT-CHAIN-026, scope=line)
// Expect: catenae: a backing names no stage of this chain that takes one: it names the stage by

#include <vector>

#include "catenae/chain.h"
#include "catenae/gain.h"
#include "catenae/named.h"
#include "catenae/steady.h"
#include "catenae_fixtures/backed.h"

using lag_t = catenae_fixtures::lagged<float, 2>;

void reset_it(std::vector<float>& line) noexcept;


void reset_it(std::vector<float>& line) noexcept {
    const auto                      c = catenae::gain<float, 2>(1.0f, 0) | lag_t({4, 8});
    catenae::memory_of<decltype(c)> m{};
#ifdef CATENAE_CF_CONTROL
    struct outer {};
    const auto                      h = catenae::chain(catenae::name<outer>(catenae::steady<lag_t>(lag_t({4, 8}))));
    catenae::memory_of<decltype(h)> n{};
    h.reset(n.state, catenae::backing<lag_t>(line));
    c.reset(m.state, catenae::backing<lag_t>(line));
#else
    struct outer {};
    const auto                      h = catenae::chain(catenae::name<outer>(catenae::steady<lag_t>(lag_t({4, 8}))));
    catenae::memory_of<decltype(h)> n{};
    h.reset(n.state, catenae::backing<outer>(line));
    c.reset(m.state, catenae::backing<lag_t>(line));
#endif
}
