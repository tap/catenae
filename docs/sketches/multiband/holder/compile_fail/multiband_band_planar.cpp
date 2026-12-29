// Copyright 2026 Timothy Place
//
// A band that writes its channels apart.
// Alone
// Expect: sketch: a multiband's bands read and write interleaved frames, as its crossover writes

#include "catenae/gain.h"
#include "catenae/interleave.h"
#include "sketch/multiband.h"

namespace cf {

    using split = sketch::crossover<float, 2, 2, 4, sketch::redesign::steps>;
    using trim  = catenae::gain<float, 2>;
#ifdef SKETCH_CF_CONTROL
    using band = catenae::gain<float, 2>;
#else
    using band = catenae::deinterleave<float, 2>;
#endif

    auto made(const split& x, const trim& t, const band& b) {
        return sketch::multiband_of(x, t, b);
    }

} // namespace cf
