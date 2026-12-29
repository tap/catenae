// Copyright 2026 Timothy Place
//
// A band given as the const type `decltype` gives a constant: catenae's own words, as any holder's.
// Expect: catenae: .*const

#include "catenae/delay.h"
#include "catenae/gain.h"
#include "sketch/each_band.h"

namespace cf {

    constexpr catenae::gain<float, 1> half{0.5f, 0};

#ifdef SKETCH_CF_CONTROL
    static_assert(sizeof(sketch::each_band<std::remove_const_t<decltype(half)>, catenae::delay<float, 1, 3>>) > 0);
#else
    static_assert(sizeof(sketch::each_band<decltype(half), catenae::delay<float, 1, 3>>) > 0);
#endif

} // namespace cf
