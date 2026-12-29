// Copyright 2026 Timothy Place
//
// Bands that read two sample formats.
// Alone
// Expect: sketch: each_band<>'s bands read one sample format and one layout

#include "catenae/convert.h"
#include "catenae/delay.h"
#include "catenae/gain.h"
#include "sketch/each_band.h"

namespace cf {

    using catenae::operator|;

#ifdef SKETCH_CF_CONTROL
    static_assert(sizeof(sketch::each_band<catenae::gain<float, 1>, catenae::gain<float, 1>>) > 0);
#else
    static_assert(sizeof(sketch::each_band<catenae::gain<float, 1>, catenae::convert<catenae::q31, float, 1>>) > 0);
#endif

} // namespace cf
