// Copyright 2026 Timothy Place
//
// A band that gives its frames in groups: inside steady<> it gives one for one.
// @relation(CAT-MULTIBAND-004, scope=line)
// Expect: catenae: a multiband's bands are frame-synchronous: wrap a bursting band in steady<>
// Never: catenae: (each_band|one stage|a multiband( has| carries| aligns|'s band( |s (are stages|read|run))))

#include "catenae/fft_fir.h"
#include "catenae/gain.h"
#include "catenae/multiband.h"
#include "catenae/steady.h"

namespace cf {

    using split = catenae::crossover<float, 1, 2>;
    using trim  = catenae::gain<float, 1>;
#ifdef CATENAE_CF_CONTROL
    using band = catenae::steady<catenae::fft_fir<float, 1, 65, 64>>;
#else
    using band = catenae::fft_fir<float, 1, 65, 64>;
#endif

    inline auto made(const split& crossover, const trim& low, const band& high) {
        return catenae::multiband_of(crossover, low, high);
    }

} // namespace cf
