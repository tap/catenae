// Copyright 2026 Timothy Place
//
// A band of a recursive filter between two gains, aligned by type: its latency is not exact, so no wait
// can be sized, and the message names the holder that delays none.
// @relation(CAT-EACH-BAND-004, scope=line)
// Expect: catenae: each_band<> aligns bands whose latency is exact.*write each_band_by_caller<...> and place a delay
// Never: catenae: each_band<>( aligns by| carries| splits|'s bands)

#include "catenae/biquad.h"
#include "catenae/each_band.h"
#include "catenae/gain.h"

using band = catenae::biquad<float, 1>;
using trim = catenae::gain<float, 1>;
#ifdef CATENAE_CF_CONTROL
using held = catenae::each_band_by_caller<trim, band, trim>;
#else
using held = catenae::each_band<trim, band, trim>;
#endif
static_assert(held::bands == 3, "the type is formed");
