// Copyright 2026 Timothy Place
//
// Two stages for a crossover of three bands, by the maker: one message, and none of the chain's.
// @relation(CAT-MULTIBAND-004, scope=line)
// Expect: catenae: a multiband has one stage for each of its crossover's bands
// Never: catenae: (each_band|one stage|a multiband( carries| aligns|'s))

#include "catenae/gain.h"
#include "catenae/multiband.h"

namespace cf {

    using split = catenae::crossover<float, 2, 3>;
    using trim  = catenae::gain<float, 2>;

    inline auto made(const split& crossover, const trim& level) {
#ifdef CATENAE_CF_CONTROL
        return catenae::multiband_of(crossover, level, level, level);
#else
        return catenae::multiband_of(crossover, level, level);
#endif
    }

} // namespace cf
