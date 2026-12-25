// Copyright 2026 Timothy Place
//
// A band looked up by a type two bands have.
// Expect: sketch: stage<T>..: this each_band<> has more than one band of type T

#include "catenae/delay.h"
#include "catenae/gain.h"
#include "sketch/each_band.h"

namespace cf {

    using catenae::operator|;

    using pair = sketch::each_band<catenae::gain<float, 1>, catenae::delay<float, 1, 3>, catenae::delay<float, 1, 3>>;
    using dly  = catenae::delay<float, 1, 3>;

#ifdef SKETCH_CF_CONTROL
    auto& found(pair& p) {
        return p.stage<catenae::gain<float, 1>>();
    }
    auto& third(pair& p) {
        return p.stage<2>();
    }
    using used = dly;
#else
    auto& found(pair& p) {
        return p.stage<dly>();
    }
#endif

} // namespace cf
