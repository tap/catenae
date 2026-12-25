// Copyright 2026 Timothy Place
//
// Two stages for a crossover of three bands, by the maker: one message, and none of the chain's.
// Alone
// Expect: sketch: a multiband has one stage for each of its crossover's bands

#include "catenae/gain.h"
#include "sketch/multiband.h"

namespace cf {

    using split = sketch::crossover<float, 2, 3>;
    using trim  = catenae::gain<float, 2>;

    auto made(const split& x, const trim& t) {
#ifdef SKETCH_CF_CONTROL
        return sketch::multiband_of(x, t, t, t);
#else
        return sketch::multiband_of(x, t, t);
#endif
    }

} // namespace cf
