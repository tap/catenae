// Copyright 2026 Timothy Place
//
// A band that writes its channels apart, where a crossover writes frames.
// @relation(CAT-MULTIBAND-004, CAT-MULTIBAND-005, scope=line)
// Expect: catenae: a multiband's bands read and write interleaved frames, as its crossover writes
// Never: catenae: (each_band|one stage|a multiband( has| carries| aligns|'s band( |s (are|run|read and write its))))

#include "catenae/gain.h"
#include "catenae/interleave.h"
#include "catenae/multiband.h"

namespace cf {

    using split = catenae::crossover<float, 2, 2>;
    using trim  = catenae::gain<float, 2>;
#ifdef CATENAE_CF_CONTROL
    using band = catenae::gain<float, 2>;
#else
    using band = catenae::deinterleave<float, 2>;
#endif

    inline auto made(const split& crossover, const trim& low, const band& high) {
        return catenae::multiband_of(crossover, low, high);
    }

} // namespace cf
