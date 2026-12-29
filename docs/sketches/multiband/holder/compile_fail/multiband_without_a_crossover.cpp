// Copyright 2026 Timothy Place
//
// A multiband whose first part is a gain.
// Alone
// Expect: sketch: a multiband's first part is a crossover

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
    static_assert(sizeof(sketch::multiband<trim, trim, trim, trim>) > 0);
#endif

} // namespace cf
