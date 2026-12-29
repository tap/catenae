// Copyright 2026 Timothy Place
//
// A band at twice the rate beside one at the input's.
// @relation(CAT-EACH-BAND-003, scope=line)
// Expect: catenae: each_band<>'s bands run at one ratio
// Never: catenae: each_band<>( |'s bands (are|read|write))

#include "catenae/each_band.h"
#include "catenae/gain.h"
#include "catenae_fixtures/stages.h"

#ifdef CATENAE_CF_CONTROL
using unlike = catenae_fixtures::up2_toy<1>;
#else
using unlike = catenae::gain<float, 1>;
#endif
using held = catenae::each_band_by_caller<catenae_fixtures::up2_toy<1>, unlike, catenae_fixtures::up2_toy<1>>;
static_assert(held::bands == 3, "the type is formed");
