// Copyright 2026 Timothy Place
//
// A band that writes another format.
// Alone
// Expect: sketch: each_band<>'s bands write one sample format and one layout

#include "catenae/convert.h"
#include "catenae/delay.h"
#include "catenae/gain.h"
#include "sketch/each_band.h"

namespace cf {

    using catenae::operator|;

#ifdef SKETCH_CF_CONTROL
    static_assert(
        sizeof(sketch::each_band<catenae::convert<float, catenae::q31, 1>, catenae::convert<float, catenae::q31, 1>>)
        > 0);
#else
    static_assert(sizeof(sketch::each_band<catenae::gain<float, 1>, catenae::convert<float, catenae::q31, 1>>) > 0);
#endif

} // namespace cf
