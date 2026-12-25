// Copyright 2026 Timothy Place
//
// Four stages for a crossover of three bands.
// Alone
// Expect: sketch: a multiband has one stage for each of its crossover's bands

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
    static_assert(sizeof(sketch::multiband<split, trim, trim, trim, trim>) > 0);
#endif

} // namespace cf
