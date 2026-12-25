// Copyright 2026 Timothy Place
//
// A band sum of one band sums nothing.
// Expect: sketch: a band sum has two bands or more
// Alone

#include "sketch/band_sum.h"
#include "sketch/crossover.h"

namespace cf {

#ifdef SKETCH_CF_CONTROL
    constexpr std::size_t k_bands = 2;
#else
    constexpr std::size_t k_bands = 1;
#endif
    static_assert(sizeof(sketch::band_sum<float, 2, k_bands>) > 0);

} // namespace cf
