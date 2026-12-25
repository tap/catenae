// Copyright 2026 Timothy Place
//
// A filter in a band of a multiband, by its maker: told the maker to write.
// Alone
// Expect: sketch: a multiband aligns bands whose latency is exact; .*write multiband_of<align::by_caller>

#include "catenae/biquad.h"
#include "catenae/gain.h"
#include "sketch/multiband.h"

namespace cf {

    using split = sketch::crossover<float, 2, 3>;
    using trim  = catenae::gain<float, 2>;

    using bell = catenae::biquad<float, 2>;

    auto made(const split& x, const trim& t, const bell& b) {
#ifdef SKETCH_CF_CONTROL
        return sketch::multiband_of<catenae::align::by_caller>(x, t, b, t);
#else
        return sketch::multiband_of(x, t, b, t);
#endif
    }

} // namespace cf
