// Copyright 2026 Timothy Place
//
// A stage whose reset takes a span of another type than its backing_value.
// @relation(CAT-STAGE-025, scope=line)
// Expect: catenae: a stage with a backing declares void reset\(state&, span<backing_value>\) const noexcept

#ifndef CATENAE_CF_CONTROL
#define CF_RESET_SPAN double
#endif
#include "catenae/chain.h"
#include "cf_backing.h"

constexpr auto k_chain = catenae::chain(cf::backed_stage{});
static_assert(sizeof(k_chain) != 0, "the chain is formed");
