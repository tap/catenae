// Copyright 2026 Timothy Place
//
// A chain that ends in a crossover in the crossover's place, by the maker: the message says to write the
// chain, which the control does.
// @relation(CAT-MULTIBAND-003, CAT-MULTIBAND-004, scope=line)
// Expect: catenae: a multiband's first part is a crossover, .*a chain that ends in one is written `chain . each_band
// Never: catenae: (each_band|one stage|a multiband( has| carries| aligns|'s band))

#include "catenae/band_sum.h"
#include "catenae/each_band.h"
#include "catenae/gain.h"
#include "catenae/multiband.h"

namespace cf {

    using split = catenae::crossover<float, 2, 2>;
    using trim  = catenae::gain<float, 2>;

    inline auto made(const split& crossover, const trim& level) {
#ifdef CATENAE_CF_CONTROL
        return level | crossover | catenae::each_band{level, level} | catenae::band_sum<float, 2, 2>{};
#else
        return catenae::multiband_of(level | crossover, level, level);
#endif
    }

} // namespace cf
