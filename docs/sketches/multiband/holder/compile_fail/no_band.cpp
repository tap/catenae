// Copyright 2026 Timothy Place
//
// A holder of no band.
// Alone
// Expect: sketch: each_band<> has at least one band

#include "catenae/delay.h"
#include "catenae/gain.h"
#include "sketch/each_band.h"

namespace cf {

    using catenae::operator|;

#ifdef SKETCH_CF_CONTROL
    static_assert(sizeof(sketch::each_band<catenae::gain<float, 1>>) > 0);
#else
    static_assert(sizeof(sketch::each_band<>) > 0);
#endif

} // namespace cf
