// Copyright 2026 Timothy Place
//
// A stage with a control inside a named chain of its own chunk, behind a stage that bursts:
// the rule walks into what the chain holds.
// @relation(CAT-CONTROL-005, scope=line)
// Expect: catenae: a stage that takes a control or a key follows only frame-synchronous stages of ratio 1

#include "catenae/named.h"
#include "catenae_fixtures/controlled.h"
#include "catenae_fixtures/stages.h"

struct inner;
#ifdef CATENAE_CF_CONTROL
constexpr auto k_chain = catenae::name<inner>(catenae::with_chunk<16>(catenae::chain(catenae_fixtures::swept<1>{})))
                         | catenae_fixtures::segmented_stage<1, 16>{};
#else
constexpr auto k_chain = catenae_fixtures::segmented_stage<1, 16>{}
                         | catenae::name<inner>(catenae::with_chunk<16>(catenae::chain(catenae_fixtures::swept<1>{})));
#endif

static_assert(sizeof(k_chain) != 0, "the chain is formed");
