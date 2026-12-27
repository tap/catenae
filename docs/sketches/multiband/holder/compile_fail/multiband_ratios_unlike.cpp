// Copyright 2026 Timothy Place
//
// A band at twice the rate of the other.
// Alone
// Expect: sketch: a multiband's bands run at one ratio

#include "catenae/gain.h"
#include "catenae/resample.h"
#include "sketch/multiband.h"

namespace cf {

    using split = sketch::crossover<float, 1, 2, 4, sketch::redesign::steps>;
    using trim  = catenae::gain<float, 1>;
#ifdef SKETCH_CF_CONTROL
    using band = catenae::gain<float, 1>;
#else
    using band = catenae::up2<float, 1>;
#endif

    auto made(const split& x, const trim& t, const band& b) {
        return sketch::multiband_of(x, t, b);
    }

} // namespace cf
