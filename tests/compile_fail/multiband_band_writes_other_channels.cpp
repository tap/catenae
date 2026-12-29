// Copyright 2026 Timothy Place
//
// A band that writes one channel of the two it reads.
// @relation(CAT-MULTIBAND-004, CAT-MULTIBAND-005, scope=line)
// Expect: catenae: a multiband's band writes as many channels as its crossover reads
// Never: catenae: (each_band|one stage|a multiband( has| carries| aligns|'s band( reads|s)))

#include "catenae/gain.h"
#include "catenae/mix.h"
#include "catenae/multiband.h"

namespace cf {

    using split = catenae::crossover<float, 2, 3>;
    using trim  = catenae::gain<float, 2>;

#ifdef CATENAE_CF_CONTROL
    static_assert(sizeof(catenae::multiband<split, trim, trim, trim>) != 0, "the type is formed");
#else
    static_assert(sizeof(catenae::multiband<split, trim, catenae::mix<float, 2, 1>, trim>) != 0, "the type is formed");
#endif

} // namespace cf
