// Copyright 2026 Timothy Place
//
// A band that writes fewer channels than it reads.
// Alone
// Expect: sketch: a multiband's band writes as many channels as its crossover reads

#include "catenae/delay.h"
#include "catenae/gain.h"
#include "catenae/mix.h"
#include "sketch/multiband.h"

namespace cf {

    using catenae::operator|;

    using split = sketch::crossover<float, 2, 3>;
    using trim  = catenae::gain<float, 2>;

#ifdef SKETCH_CF_CONTROL
    static_assert(sizeof(sketch::multiband<split, trim, trim, trim>) > 0);
#else
    static_assert(sizeof(sketch::multiband<split, trim, catenae::mix<float, 2, 1>, trim>) > 0);
#endif

} // namespace cf
