// Copyright 2026 Timothy Place
//
// A backing whose name is on a holder of two and on one of the two inside it: it finds both. With
// another name inside, each is bound by its own.
// @relation(CAT-CHAIN-026, CAT-NAMED-005, scope=line)
// Expect: catenae: a backing's type or name finds more than one stage of this chain that takes one: name each

#include <vector>

#include "catenae/chain.h"
#include "catenae/named.h"
#include "catenae_fixtures/backed.h"

using lag_t = catenae_fixtures::lagged<float, 2>;
struct first;
struct second;

void reset_it(std::vector<float>& line, std::vector<float>& other) noexcept;


void reset_it(std::vector<float>& line, std::vector<float>& other) noexcept {
#ifdef CATENAE_CF_CONTROL
    using inside = second;
#else
    using inside = first;
#endif
    const auto                      pair = catenae::name<inside>(lag_t({4, 8})) | lag_t({4, 8});
    const auto                      c    = catenae::chain(catenae::name<first>(pair));
    catenae::memory_of<decltype(c)> m{};
    c.reset(m, catenae::backing<inside>(line), catenae::backing<lag_t>(other));
}
