// Copyright 2026 Timothy Place
//
// A chain that ends in a crossover, in the crossover's place: told to write the chain with `|`.
// Alone
// Expect: sketch: a multiband's first part is a crossover, .*a chain that ends in one is written `chain . each_band

#include "catenae/gain.h"
#include "sketch/multiband.h"

namespace cf {

    using catenae::operator|;

    using split = sketch::crossover<float, 2, 2>;
    using trim  = catenae::gain<float, 2>;

    auto made(const split& x, const trim& t) {
#ifdef SKETCH_CF_CONTROL
        return t | x | sketch::each_band{t, t} | sketch::band_sum<float, 2, 2>{};
#else
        return sketch::multiband_of(t | x, t, t);
#endif
    }

} // namespace cf
