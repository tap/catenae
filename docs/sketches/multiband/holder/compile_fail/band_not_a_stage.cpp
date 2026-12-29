// Copyright 2026 Timothy Place
//
// A band that is no stage.
// Expect: sketch: each_band<>'s bands are stages

#include "catenae/delay.h"
#include "catenae/gain.h"
#include "sketch/each_band.h"

namespace cf {

    using catenae::operator|;

#ifdef SKETCH_CF_CONTROL
    static_assert(sizeof(sketch::each_band<catenae::gain<float, 1>>) > 0);
#else
    static_assert(sizeof(sketch::each_band<catenae::gain<float, 1>, int>) > 0);
#endif

} // namespace cf
