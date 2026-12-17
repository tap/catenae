// Copyright 2026 Timothy Place
//
// A chain that holds one stage with a control twice, under one type: a control names its stage
// by its type or its name, so two would be one name for two stages. Naming one compiles.
// @relation(CAT-CONTROL-004, scope=line)
// Expect: catenae: a stage with a control or a key has one type or name in its chain, and an emit.*a name of its own

#include "catenae/named.h"
#include "catenae_fixtures/controlled.h"

struct second;
#ifdef CATENAE_CF_CONTROL
constexpr auto k_chain = catenae_fixtures::swept<1>{} | catenae::named<second, catenae_fixtures::swept<1>>{};
#else
constexpr auto k_chain = catenae_fixtures::swept<1>{} | catenae_fixtures::swept<1>{};
#endif

static_assert(sizeof(k_chain) != 0, "the chain is formed");
