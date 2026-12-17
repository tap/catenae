// Copyright 2026 Timothy Place
//
// A stage with a control named by another named stage's whole type: that type would find both,
// the first as its own and the second by its name. Another name compiles.
// @relation(CAT-CONTROL-004, scope=line)
// Expect: catenae: a stage with a control or a key has one type or name in its chain, and an emit.*a name of its own

#include "catenae/named.h"
#include "catenae_fixtures/controlled.h"

using swept_t = catenae_fixtures::swept<1>;
struct first;
struct second;
using first_t = catenae::named<first, swept_t>;
#ifdef CATENAE_CF_CONTROL
constexpr auto k_chain = first_t{} | catenae::named<second, swept_t>{};
#else
constexpr auto k_chain = first_t{} | catenae::named<first_t, swept_t>{};
#endif

static_assert(sizeof(k_chain) != 0, "the chain is formed");
