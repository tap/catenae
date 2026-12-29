// Copyright 2026 Timothy Place
//
// Bands of 1, 2 and 3 channels after a stereo crossover of three: six in all, so the chain's own joint
// would pass them.
// @relation(CAT-MULTIBAND-004, CAT-MULTIBAND-005, scope=line)
// Expect: catenae: a multiband's band reads as many channels as its crossover does
// Never: catenae: (each_band|one stage|a multiband( has| carries| aligns|'s band( writes|s)))

#include "catenae/gain.h"
#include "catenae/multiband.h"

namespace cf {

    using split = catenae::crossover<float, 2, 3>;
    using trim  = catenae::gain<float, 2>;

#ifdef CATENAE_CF_CONTROL
    static_assert(sizeof(catenae::multiband<split, trim, trim, trim>) != 0, "the type is formed");
#else
    static_assert(sizeof(catenae::multiband<split, catenae::gain<float, 1>, trim, catenae::gain<float, 3>>) != 0,
                  "the type is formed");
#endif

} // namespace cf
