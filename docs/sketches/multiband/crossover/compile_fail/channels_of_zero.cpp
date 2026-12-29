// Copyright 2026 Timothy Place
//
// A crossover of no channel.
// Expect: sketch: a crossover has a channel or more
// Alone

#include "sketch/band_sum.h"
#include "sketch/crossover.h"

namespace cf {

#ifdef SKETCH_CF_CONTROL
    constexpr std::size_t k_ch = 1;
#else
    constexpr std::size_t k_ch = 0;
#endif
    static_assert(sizeof(sketch::crossover<float, k_ch, 4>) > 0);

} // namespace cf
