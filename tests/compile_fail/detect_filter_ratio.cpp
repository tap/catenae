// Copyright 2026 Timothy Place
//
// A compressor whose detector's filter changes the rate: a frame in would not have one detected
// frame.
// @relation(CAT-DETECT-004, scope=line)
// Expect: a detector's filter is 1:1

#include "catenae/biquad.h"
#include "catenae/compressor.h"
#include "catenae/resample.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using filter = catenae::biquad<float, 1>;
#else
    using filter = catenae::up2<float, 1>;
#endif

    static_assert(sizeof(catenae::compressor<float, 1, catenae::detect::input<filter>>) > 0, "the type is formed");

} // namespace cf
