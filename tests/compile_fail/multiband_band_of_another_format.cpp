// Copyright 2026 Timothy Place
//
// A band in double after a crossover in float.
// @relation(CAT-MULTIBAND-004, CAT-MULTIBAND-005, scope=line)
// Expect: catenae: a multiband's bands read and write its crossover's sample format
// Never: catenae: (each_band|one stage|a multiband( has| carries| aligns|'s band( |s (are|run|read and write int))))

#include "catenae/gain.h"
#include "catenae/multiband.h"

namespace cf {

    using split = catenae::crossover<float, 2, 2>;
    using trim  = catenae::gain<float, 2>;
#ifdef CATENAE_CF_CONTROL
    using band = catenae::gain<float, 2>;
#else
    using band = catenae::gain<double, 2>;
#endif

    inline auto made(const split& crossover, const trim& low, const band& high) {
        return catenae::multiband_of(crossover, low, high);
    }

} // namespace cf
