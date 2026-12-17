// Copyright 2026 Timothy Place
//
// A stage with a backing rested by the traits' reset, which takes none.
// @relation(CAT-STAGE-003, scope=line)
// Expect: catenae: a stage with a backing is reset with it

#include <vector>

#include "catenae/chain.h"
#include "catenae/delay.h"
#include "catenae/gain.h"
#include "catenae_fixtures/backed.h"

using lag_t = catenae_fixtures::lagged<float, 2>;

void reset_it(std::vector<float>& line) noexcept;


void reset_it(std::vector<float>& line) noexcept {
    const auto                      c = catenae::gain<float, 2>(1.0f, 0) | lag_t({4, 8});
    catenae::memory_of<decltype(c)> m{};
#ifdef CATENAE_CF_CONTROL
    catenae::delay<float, 2, 4>::state st{};
    catenae::stage_traits<catenae::delay<float, 2, 4>>::reset(catenae::delay<float, 2, 4>{}, st);
    c.reset(m.state, catenae::backing<lag_t>(line));
#else
    lag_t::state st{};
    catenae::stage_traits<lag_t>::reset(lag_t({4, 8}), st);
    c.reset(m.state, catenae::backing<lag_t>(line));
#endif
}
