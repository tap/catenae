// Copyright 2026 Timothy Place
//
// A band that gives its frames in groups.
// Alone
// Expect: sketch: a multiband's bands are frame-synchronous: wrap a bursting band in steady<>

#include "catenae/fft_fir.h"
#include "catenae/gain.h"
#include "catenae/steady.h"
#include "sketch/multiband.h"

namespace cf {

    using split = sketch::crossover<float, 1, 2, 4, sketch::redesign::steps>;
    using trim  = catenae::gain<float, 1>;
#ifdef SKETCH_CF_CONTROL
    using band = catenae::steady<catenae::fft_fir<float, 1, 65, 64>>;
#else
    using band = catenae::fft_fir<float, 1, 65, 64>;
#endif

    auto made(const split& x, const trim& t, const band& b) {
        return sketch::multiband_of(x, t, b);
    }

} // namespace cf
