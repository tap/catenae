// Copyright 2026 Timothy Place
//
// A band of another sample format.
// Alone
// Expect: sketch: a multiband's bands read and write its crossover's sample format

#include "catenae/gain.h"
#include "sketch/multiband.h"

namespace cf {

    using split = sketch::crossover<float, 2, 2, 4, sketch::redesign::steps>;
    using trim  = catenae::gain<float, 2>;
#ifdef SKETCH_CF_CONTROL
    using band = catenae::gain<float, 2>;
#else
    using band = catenae::gain<double, 2>;
#endif

    auto made(const split& x, const trim& t, const band& b) {
        return sketch::multiband_of(x, t, b);
    }

} // namespace cf
