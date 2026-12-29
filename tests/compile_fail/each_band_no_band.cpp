// Copyright 2026 Timothy Place
//
// A holder of no band.
// @relation(CAT-EACH-BAND-003, scope=line)
// Expect: catenae: each_band<> has at least one band
// Never: catenae: each_band<>('s bands| splits| aligns| carries)

#include "catenae/each_band.h"
#include "catenae/gain.h"

#ifdef CATENAE_CF_CONTROL
using held = catenae::each_band<catenae::gain<float, 1>>;
#else
using held = catenae::each_band<>;
#endif
static_assert(sizeof(held) != 0, "the type is formed");
