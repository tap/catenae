// Copyright 2026 Timothy Place
//
// A multiband whose first part counts its bands and does not write them: a band sum.
// Alone
// Expect: sketch: a multiband's first part is a crossover

#include "catenae/gain.h"
#include "sketch/multiband.h"

namespace cf {

    using split = sketch::crossover<float, 2, 3>;
    using trim  = catenae::gain<float, 2>;

#ifdef SKETCH_CF_CONTROL
    static_assert(sizeof(sketch::multiband<split, trim, trim, trim>) > 0);
#else
    static_assert(sizeof(sketch::multiband<sketch::band_sum<float, 2, 3>, trim, trim, trim>) > 0);
#endif

} // namespace cf
