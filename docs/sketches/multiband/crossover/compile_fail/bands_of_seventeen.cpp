// Copyright 2026 Timothy Place
//
// More bands than the sketch has.
// Expect: sketch: a crossover has at most 16 bands
// Alone

#include "sketch/band_sum.h"
#include "sketch/crossover.h"

namespace cf {

#ifdef SKETCH_CF_CONTROL
    constexpr std::size_t k_bands = 16;
#else
    constexpr std::size_t k_bands = 17;
#endif
    static_assert(sizeof(sketch::crossover<float, 2, k_bands>) > 0);

} // namespace cf
