// Copyright 2026 Timothy Place
//
// A band that is no stage.
// @relation(CAT-EACH-BAND-003, scope=line)
// Expect: catenae: each_band<>'s bands are stages

#include "catenae/each_band.h"
#include "catenae/gain.h"

#ifdef CATENAE_CF_CONTROL
using band = catenae::gain<float, 2>;
#else
using band = int;
#endif
using held = catenae::each_band<catenae::gain<float, 1>, band, catenae::gain<float, 1>>;
static_assert(held::bands == 3, "the type is formed");
