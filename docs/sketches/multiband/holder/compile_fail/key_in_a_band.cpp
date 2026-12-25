// Copyright 2026 Timothy Place
//
// A stage with a key in a band.
// Alone
// Expect: sketch: each_band<> carries no key: a stage in a band hears its own band alone

#include "catenae/gain.h"
#include "catenae_fixtures/keyed.h"
#include "sketch/each_band.h"

namespace cf {

    using catenae::operator|;

#ifdef SKETCH_CF_CONTROL
    static_assert(sizeof(sketch::each_band<catenae::gain<float, 1>, catenae::gain<float, 1>>) > 0);
#else
    static_assert(sizeof(sketch::each_band_by_caller<catenae::gain<float, 1>, catenae_fixtures::added<float, 1, 1>>)
                  > 0);
#endif

} // namespace cf
