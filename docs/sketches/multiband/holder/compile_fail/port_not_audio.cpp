// Copyright 2026 Timothy Place
//
// A band that reads a wire format.
// Expect: sketch: each_band<> splits the channels of an audio port

#include "catenae/delay.h"
#include "catenae/gain.h"
#include "catenae/unpack.h"
#include "sketch/each_band.h"

namespace cf {

    using catenae::operator|;

#ifdef SKETCH_CF_CONTROL
    static_assert(sizeof(sketch::each_band<catenae::gain<float, 1>, catenae::gain<float, 1>>) > 0);
#else
    static_assert(
        sizeof(sketch::each_band<catenae::unpack<catenae::wire::s16le, 1>, catenae::unpack<catenae::wire::s16le, 1>>)
        > 0);
#endif

} // namespace cf
