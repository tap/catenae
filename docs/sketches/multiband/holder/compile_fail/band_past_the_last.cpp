// Copyright 2026 Timothy Place
//
// A band looked up past the last.
// Expect: sketch: stage<I>..: this each_band<> has fewer bands

#include "catenae/delay.h"
#include "catenae/gain.h"
#include "sketch/each_band.h"

namespace cf {

    using catenae::operator|;

    using pair = sketch::each_band<catenae::gain<float, 1>, catenae::delay<float, 1, 3>, catenae::delay<float, 1, 3>>;
    using dly  = catenae::delay<float, 1, 3>;

#ifdef SKETCH_CF_CONTROL
    auto& found(pair& p) {
        return p.stage<2>();
    }
    using used = dly;
#else
    auto& found(pair& p) {
        return p.stage<3>();
    }
#endif

} // namespace cf
