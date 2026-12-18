// Copyright 2026 Timothy Place
//
// A chain that holds one keyed stage twice, under one type: a key names its stage by its type
// or its name. Naming one compiles.
// @relation(CAT-CONTROL-004, scope=line)
// Expect: catenae: a stage with a control or a key has one type or name in its chain, and an emit.*a name of its own

#include "catenae/named.h"
#include "catenae_fixtures/keyed.h"

using added_t = catenae_fixtures::added<float, 1, 1>;
struct second;
#ifdef CATENAE_CF_CONTROL
constexpr auto k_chain = added_t{} | catenae::named<second, added_t>{};
#else
constexpr auto k_chain = added_t{} | added_t{};
#endif

static_assert(sizeof(k_chain) != 0, "the chain is formed");
