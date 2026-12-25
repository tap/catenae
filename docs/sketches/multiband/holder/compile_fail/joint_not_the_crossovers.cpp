// Copyright 2026 Timothy Place
//
// Written out, a holder whose bands are not the crossover's channels: catenae's own joint.
// Expect: catenae: one stage's output and the next stage's input have different channel counts

#include "catenae/delay.h"
#include "catenae/gain.h"
#include "sketch/multiband.h"

namespace cf {

    using catenae::operator|;

    using split = sketch::crossover<float, 2, 3>;
    using trim  = catenae::gain<float, 2>;

#ifdef SKETCH_CF_CONTROL
    static_assert(sizeof(catenae::chain<split, sketch::each_band<trim, trim, trim>>) > 0);
#else
    static_assert(sizeof(catenae::chain<split, sketch::each_band<trim, trim>>) > 0);
#endif

} // namespace cf
