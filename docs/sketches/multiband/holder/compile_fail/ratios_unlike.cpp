// Copyright 2026 Timothy Place
//
// A band at another ratio.
// Alone
// Expect: sketch: each_band<>'s bands run at one ratio

#include "catenae/delay.h"
#include "catenae/gain.h"
#include "catenae_fixtures/stages.h"
#include "sketch/each_band.h"

namespace cf {

    using catenae::operator|;

#ifdef SKETCH_CF_CONTROL
    static_assert(sizeof(sketch::each_band_by_caller<catenae_fixtures::up2_toy<1>, catenae_fixtures::up2_toy<1>>) > 0);
#else
    static_assert(sizeof(sketch::each_band_by_caller<catenae::gain<float, 1>, catenae_fixtures::up2_toy<1>>) > 0);
#endif

} // namespace cf
