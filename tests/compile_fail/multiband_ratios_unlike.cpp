// Copyright 2026 Timothy Place
//
// A band at twice the rate of the other.
// @relation(CAT-MULTIBAND-004, scope=line)
// Expect: catenae: a multiband's bands run at one ratio
// Never: catenae: (each_band|one stage|a multiband( has| carries| aligns|'s band( |s (are|read))))

#include "catenae/gain.h"
#include "catenae/multiband.h"
#include "catenae/resample.h"

namespace cf {

    using split = catenae::crossover<float, 1, 2>;
    using trim  = catenae::gain<float, 1>;
#ifdef CATENAE_CF_CONTROL
    using band = catenae::gain<float, 1>;
#else
    using band = catenae::up2<float, 1>;
#endif

    inline auto made(const split& crossover, const trim& low, const band& high) {
        return catenae::multiband_of(crossover, low, high);
    }

} // namespace cf
