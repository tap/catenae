// Copyright 2026 Timothy Place
//
// A generator that declares a backing: a generator takes none.
// @relation(CAT-CHAIN-031, scope=line)
// Expect: catenae: a generator takes no backing

#ifndef CATENAE_CF_CONTROL
#define CF_GENERATOR_BACKING
#endif
#include "catenae/chain.h"
#include "catenae/emit.h"
#include "cf_backing.h"

constexpr auto k_chain = catenae::chain(catenae::emit<1, cf::plain_generator>(cf::plain_generator{}));
static_assert(sizeof(k_chain) != 0, "the chain is formed");
