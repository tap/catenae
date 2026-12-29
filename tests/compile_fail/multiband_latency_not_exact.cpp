// Copyright 2026 Timothy Place
//
// A recursive filter in a band, by the maker: its latency is not exact, and the message names the maker
// that holds no band back, which the control calls.
// @relation(CAT-MULTIBAND-004, CAT-MULTIBAND-006, scope=line)
// Expect: catenae: a multiband aligns bands whose latency is exact.*write multiband_of<align::by_caller>\(...\)
// Never: catenae: (each_band|one stage|a multiband( has| carries| aligns its|'s))

#include "catenae/biquad.h"
#include "catenae/gain.h"
#include "catenae/multiband.h"

namespace cf {

    using split = catenae::crossover<float, 2, 2>;
    using trim  = catenae::gain<float, 2>;
    using bell  = catenae::biquad<float, 2>;

    inline auto made(const split& crossover, const trim& low, const bell& high) {
#ifdef CATENAE_CF_CONTROL
        return catenae::multiband_of<catenae::align::by_caller>(crossover, low, high);
#else
        return catenae::multiband_of(crossover, low, high);
#endif
    }

} // namespace cf
