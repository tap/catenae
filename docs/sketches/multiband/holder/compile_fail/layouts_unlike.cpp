// Copyright 2026 Timothy Place
//
// A planar band beside an interleaved one.
// Alone
// Expect: sketch: each_band<>'s bands read one sample format and one layout

#include "catenae/delay.h"
#include "catenae/gain.h"
#include "catenae/interleave.h"
#include "sketch/each_band.h"

namespace cf {

    using catenae::operator|;

#ifdef SKETCH_CF_CONTROL
    static_assert(sizeof(sketch::each_band<catenae::interleave<float, 1>, catenae::interleave<float, 2>>) > 0);
#else
    static_assert(sizeof(sketch::each_band<catenae::gain<float, 1>, catenae::interleave<float, 2>>) > 0);
#endif

} // namespace cf
