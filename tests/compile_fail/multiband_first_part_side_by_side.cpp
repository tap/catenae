// Copyright 2026 Timothy Place
//
// Two stages side by side in the crossover's place, by the maker: their widths are a crossover's of two
// bands, and they do not say they split one.
// @relation(CAT-MULTIBAND-003, CAT-MULTIBAND-004, scope=line)
// Expect: catenae: a multiband's first part is a crossover, or another stage whose splits_into_bands<> says
// Never: catenae: (each_band|one stage|a multiband( has| carries| aligns|'s band))

#include "catenae/each_band.h"
#include "catenae/gain.h"
#include "catenae/mix.h"
#include "catenae/multiband.h"

namespace cf {

    using copy = catenae::mix<float, 1, 2>;
    using trim = catenae::gain<float, 2>;
#ifdef CATENAE_CF_CONTROL
    using first = catenae::crossover<float, 2, 2>;
#else
    using first = catenae::each_band<copy, copy>;
#endif

    inline auto made(const first& split, const trim& level) {
        return catenae::multiband_of(split, level, level);
    }

} // namespace cf
