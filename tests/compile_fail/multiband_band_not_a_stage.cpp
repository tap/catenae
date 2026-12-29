// Copyright 2026 Timothy Place
//
// A band that is no stage.
// @relation(CAT-MULTIBAND-004, scope=line)
// Expect: catenae: a multiband's bands are stages
// Never: catenae: (each_band|one stage|a multiband( has| carries| aligns|'s band( |s (read|run|are frame))))

#include "catenae/gain.h"
#include "catenae/multiband.h"

namespace cf {

    using split = catenae::crossover<float, 2, 3>;
    using trim  = catenae::gain<float, 2>;

#ifdef CATENAE_CF_CONTROL
    static_assert(sizeof(catenae::multiband<split, trim, trim, trim>) != 0, "the type is formed");
#else
    static_assert(sizeof(catenae::multiband<split, trim, int, trim>) != 0, "the type is formed");
#endif

} // namespace cf
