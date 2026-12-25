// Copyright 2026 Timothy Place
//
// Bands of 1, 2 and 3 channels after a stereo crossover of three: six in all.
// Alone
// Expect: sketch: a multiband's band reads as many channels as its crossover does

#include "catenae/delay.h"
#include "catenae/gain.h"
#include "sketch/multiband.h"

namespace cf {

    using catenae::operator|;

    using split = sketch::crossover<float, 2, 3>;
    using trim  = catenae::gain<float, 2>;

#ifdef SKETCH_CF_CONTROL
    static_assert(sizeof(sketch::multiband<split, trim, trim, trim>) > 0);
#else
    static_assert(sizeof(sketch::multiband<split, catenae::gain<float, 1>, trim, catenae::gain<float, 3>>) > 0);
#endif

} // namespace cf
