// Copyright 2026 Timothy Place
//
// Four stages for a crossover of three bands.
// @relation(CAT-MULTIBAND-004, scope=line)
// Expect: catenae: a multiband has one stage for each of its crossover's bands
// Never: catenae: (each_band|one stage|a multiband( carries| aligns|'s))

#include "catenae/gain.h"
#include "catenae/multiband.h"

namespace cf {

    using split = catenae::crossover<float, 2, 3>;
    using trim  = catenae::gain<float, 2>;

#ifdef CATENAE_CF_CONTROL
    static_assert(sizeof(catenae::multiband<split, trim, trim, trim>) != 0, "the type is formed");
#else
    static_assert(sizeof(catenae::multiband<split, trim, trim, trim, trim>) != 0, "the type is formed");
#endif

} // namespace cf
