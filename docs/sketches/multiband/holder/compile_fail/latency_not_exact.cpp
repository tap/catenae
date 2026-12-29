// Copyright 2026 Timothy Place
//
// A band whose latency is not exact, aligned by type.
// Alone
// Expect: sketch: each_band<> aligns bands whose latency is exact; .*each_band_by_caller<...> and place a delay

#include "catenae/biquad.h"
#include "catenae/delay.h"
#include "catenae/gain.h"
#include "sketch/each_band.h"

namespace cf {

    using catenae::operator|;

#ifdef SKETCH_CF_CONTROL
    static_assert(sizeof(sketch::each_band_by_caller<catenae::gain<float, 1>, catenae::biquad<float, 1>>) > 0);
#else
    static_assert(sizeof(sketch::each_band<catenae::gain<float, 1>, catenae::biquad<float, 1>>) > 0);
#endif

} // namespace cf
