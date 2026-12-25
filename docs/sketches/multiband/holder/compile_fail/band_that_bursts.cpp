// Copyright 2026 Timothy Place
//
// A band that is not frame-synchronous.
// Expect: sketch: each_band<>'s bands are frame-synchronous: wrap a bursting band in steady<>

#include "catenae/delay.h"
#include "catenae/gain.h"
#include "catenae/steady.h"
#include "catenae_fixtures/stages.h"
#include "sketch/each_band.h"

namespace cf {

    using catenae::operator|;

#ifdef SKETCH_CF_CONTROL
    static_assert(
        sizeof(sketch::each_band<catenae::gain<float, 1>, catenae::steady<catenae_fixtures::segmented_stage<1, 8>>>)
        > 0);
#else
    static_assert(sizeof(sketch::each_band<catenae::gain<float, 1>, catenae_fixtures::segmented_stage<1, 8>>) > 0);
#endif

} // namespace cf
