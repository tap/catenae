// Copyright 2026 Timothy Place
//
// A band at 1:2 whose latency is half a frame, between two of whole frames, aligned by type: no wait of
// half a frame can be sized.
// @relation(CAT-EACH-BAND-004, scope=line)
// Expect: catenae: each_band<> aligns by whole frames: each band's exact latency is a whole number of frames
// Never: catenae: each_band<>( aligns bands| carries| splits|'s bands)

#include "catenae/each_band.h"
#include "catenae/resample.h"
#include "catenae_fixtures/stages.h"

using band  = catenae_fixtures::up2_toy<1>;
using whole = catenae::up2<float, 1>;
#ifdef CATENAE_CF_CONTROL
using held = catenae::each_band_by_caller<whole, band, whole>;
#else
using held = catenae::each_band<whole, band, whole>;
#endif
static_assert(held::bands == 3, "the type is formed");
