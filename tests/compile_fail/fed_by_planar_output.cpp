// Copyright 2026 Timothy Place
//
// A pull side whose chain writes a planar port: fed_by writes an interleaved one.
// @relation(CAT-FED-BY-005, scope=line)
// Expect: catenae: fed_by writes an interleaved port

#include "catenae/fed_by.h"
#include "catenae/interleave.h"

#ifdef CATENAE_CF_CONTROL
constexpr auto k_chain = catenae::deinterleave<float, 2>{} | catenae::interleave<float, 2>{};
#else
constexpr auto k_chain = catenae::chain(catenae::deinterleave<float, 2>{});
#endif

static_assert(sizeof(catenae::fed_by_state<decltype(k_chain)>) != 0, "the pull side's state is formed");
