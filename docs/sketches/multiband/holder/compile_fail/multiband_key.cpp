// Copyright 2026 Timothy Place
//
// A stage with a key in a multiband's band.
// Alone
// Expect: sketch: a multiband carries no key: a stage in a band hears its own band alone

#include "catenae/gain.h"
#include "catenae_fixtures/keyed.h"
#include "sketch/multiband.h"

namespace cf {

    using split = sketch::crossover<float, 2, 3>;
    using trim  = catenae::gain<float, 2>;

#ifdef SKETCH_CF_CONTROL
    static_assert(sizeof(sketch::multiband<split, trim, trim, trim>) > 0);
#else
    static_assert(sizeof(sketch::multiband<split, trim, catenae_fixtures::added<float, 2, 1>, trim>) > 0);
#endif

} // namespace cf
