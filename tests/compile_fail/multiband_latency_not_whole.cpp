// Copyright 2026 Timothy Place
//
// A FIR of an even count of taps in a band, half a frame late, by the maker: no wait of half a frame can be
// sized, and the message names the maker that holds no band back, which the control calls.
// @relation(CAT-MULTIBAND-004, CAT-MULTIBAND-006, scope=line)
// Expect: catenae: a multiband aligns its bands by whole frames.*write multiband_of<align::by_caller>\(...\)
// Never: catenae: (each_band|one stage|a multiband( has| carries| aligns bands|'s))

#include "catenae/fir.h"
#include "catenae/gain.h"
#include "catenae/multiband.h"

namespace cf {

    using split = catenae::crossover<float, 2, 2>;
    using trim  = catenae::gain<float, 2>;
    using even  = catenae::fir<float, 2, 32>;

    inline auto made(const split& crossover, const trim& low, const even& high) {
#ifdef CATENAE_CF_CONTROL
        return catenae::multiband_of<catenae::align::by_caller>(crossover, low, high);
#else
        return catenae::multiband_of(crossover, low, high);
#endif
    }

} // namespace cf
