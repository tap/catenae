// Copyright 2026 Timothy Place
//
// A stage with a backing and no backing_size(): no caller could size it.
// @relation(CAT-STAGE-025, scope=line)
// Expect: catenae: a stage with a backing declares std::size_t backing_size\(\) const noexcept

#ifndef CATENAE_CF_CONTROL
#define CF_OMIT_BACKING_SIZE
#endif
#include "catenae/chain.h"
#include "cf_backing.h"

constexpr auto k_chain = catenae::chain(cf::backed_stage{});
static_assert(sizeof(k_chain) != 0, "the chain is formed");
