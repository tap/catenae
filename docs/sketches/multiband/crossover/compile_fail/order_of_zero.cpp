// Copyright 2026 Timothy Place
//
// A split of order 0.
// Expect: sketch: a crossover.s order is 1 to 16

#include "sketch/band_sum.h"
#include "sketch/crossover.h"

namespace cf {

#ifdef SKETCH_CF_CONTROL
    constexpr std::size_t k_order = 1;
#else
    constexpr std::size_t k_order = 0;
#endif
    static_assert(sizeof(sketch::crossover<float, 2, 4, k_order>) > 0);

} // namespace cf
