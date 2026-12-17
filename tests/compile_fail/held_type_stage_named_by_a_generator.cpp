// Copyright 2026 Timothy Place
//
// A stage with a control named by a generator's type, beside the emit with no name that holds
// one: the type would find both. Among stages with a control no order can be given, a call's
// control being matched against every entry at once. Another name compiles.
// @relation(CAT-CONTROL-004, CAT-EMIT-005, scope=line)
// Expect: catenae: a stage with a control or a key has one type or name in its chain, and an emit.*a name of its own

#include "catenae/emit.h"
#include "catenae/named.h"
#include "catenae_fixtures/controlled.h"

using generator_t = catenae_fixtures::leveled<1>;
struct scaled;
#ifdef CATENAE_CF_CONTROL
constexpr auto k_chain = catenae::emit{generator_t{}} | catenae::named<scaled, catenae_fixtures::swept<1>>{};
#else
constexpr auto k_chain = catenae::emit{generator_t{}} | catenae::named<generator_t, catenae_fixtures::swept<1>>{};
#endif

static_assert(sizeof(k_chain) != 0, "the chain is formed");
