// Copyright 2026 Timothy Place
//
// Two stages side by side in a crossover's place: they have a count of bands and the widths of one, and
// split nothing.
// Alone
// Expect: sketch: a multiband's first part is a crossover, or another stage whose splits_into_bands<>

#include "catenae/gain.h"
#include "catenae/mix.h"
#include "sketch/multiband.h"

namespace cf {

    using copy = catenae::mix<float, 1, 2>;
    using trim = catenae::gain<float, 2>;
#ifdef SKETCH_CF_CONTROL
    using first = sketch::crossover<float, 2, 2>;
#else
    using first = sketch::each_band<copy, copy>;
#endif

    auto made(const first& x, const trim& t) {
        return sketch::multiband_of(x, t, t);
    }

} // namespace cf
