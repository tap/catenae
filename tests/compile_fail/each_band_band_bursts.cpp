// Copyright 2026 Timothy Place
//
// A band that gives its frames in groups: inside steady<> it gives one for one.
// @relation(CAT-EACH-BAND-003, scope=line)
// Expect: catenae: each_band<>'s bands are frame-synchronous: wrap a bursting band in steady<>
// Never: catenae: each_band<>( |'s bands (run|read|write))

#include "catenae/each_band.h"
#include "catenae/gain.h"
#include "catenae/steady.h"
#include "catenae_fixtures/stages.h"

#ifdef CATENAE_CF_CONTROL
using band = catenae::steady<catenae_fixtures::segmented_stage<1, 8>>;
#else
using band = catenae_fixtures::segmented_stage<1, 8>;
#endif
using held = catenae::each_band<catenae::gain<float, 1>, band, catenae::gain<float, 1>>;
static_assert(held::bands == 3, "the type is formed");
