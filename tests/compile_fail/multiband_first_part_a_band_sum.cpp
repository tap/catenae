// Copyright 2026 Timothy Place
//
// A multiband whose first part counts its bands and reads them, where a crossover writes them.
// @relation(CAT-MULTIBAND-003, CAT-MULTIBAND-004, scope=line)
// Expect: catenae: a multiband's first part is a crossover, or another stage whose splits_into_bands<> says
// Never: catenae: (each_band|one stage|a multiband( has| carries| aligns|'s band))

#include "catenae/band_sum.h"
#include "catenae/gain.h"
#include "catenae/multiband.h"

namespace cf {

    using split = catenae::crossover<float, 2, 3>;
    using trim  = catenae::gain<float, 2>;

#ifdef CATENAE_CF_CONTROL
    static_assert(sizeof(catenae::multiband<split, trim, trim, trim>) != 0, "the type is formed");
#else
    static_assert(sizeof(catenae::multiband<catenae::band_sum<float, 2, 3>, trim, trim, trim>) != 0,
                  "the type is formed");
#endif

} // namespace cf
