// Copyright 2026 Timothy Place
//
// A FIR of an even count of taps in a band, half a frame late: told the maker to write.
// Alone
// Expect: sketch: a multiband aligns its bands by whole frames; .*write multiband_of<align::by_caller>

#include "catenae/fir.h"
#include "catenae/gain.h"
#include "sketch/multiband.h"

namespace cf {

    using split = sketch::crossover<float, 2, 2, 4, sketch::redesign::steps>;
    using trim  = catenae::gain<float, 2>;
#ifdef SKETCH_CF_CONTROL
    using band = catenae::fir<float, 2, 31>;
#else
    using band = catenae::fir<float, 2, 32>;
#endif

    auto made(const split& x, const trim& t, const band& b) {
        return sketch::multiband_of(x, t, b);
    }

} // namespace cf
