// Copyright 2026 Timothy Place
//
// A band past 512 bytes is a stage past 512 bytes, in a holder as anywhere.
// Expect: catenae: a stage's configuration is at most 512 bytes

#include "catenae/delay.h"
#include "catenae/gain.h"
#include "cf_large.h"
#include "sketch/each_band.h"

namespace cf {

    using catenae::operator|;

#ifdef SKETCH_CF_CONTROL
    static_assert(sizeof(sketch::each_band<cf_large::table<512>, cf_large::table<512>>) > 0);
#else
    static_assert(sizeof(sketch::each_band<cf_large::table<516>, catenae::gain<float, 1>>) > 0);
#endif

} // namespace cf
