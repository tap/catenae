// Copyright 2026 Timothy Place
//
// A design past the configuration's 512 bytes: 16 bands at order 16 in double.
// Expect: sketch: a crossover.s design is at most 512 bytes: fewer bands, a lower order, or float
// Alone

#include "sketch/band_sum.h"
#include "sketch/crossover.h"

namespace cf {

#ifdef SKETCH_CF_CONTROL
    constexpr std::size_t k_bands = 7;
#else
    constexpr std::size_t k_bands = 16;
#endif
    static_assert(sizeof(sketch::crossover<double, 1, k_bands, 16>) > 0);

} // namespace cf
