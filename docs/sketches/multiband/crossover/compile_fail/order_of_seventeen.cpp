// Copyright 2026 Timothy Place
//
// A split past the highest order the seam has.
// Expect: sketch: a crossover.s order is 1 to 16
// Alone

#include "sketch/band_sum.h"
#include "sketch/crossover.h"

namespace cf {

#ifdef SKETCH_CF_CONTROL
    constexpr std::size_t k_order = 16;
#else
    constexpr std::size_t k_order = 17;
#endif
    static_assert(sizeof(sketch::crossover<float, 2, 4, k_order>) > 0);

} // namespace cf
