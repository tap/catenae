// Copyright 2026 Timothy Place
//
// A crossover of four bands into a band sum of three: the chain refuses the joint, the ports unlike.
// Expect: catenae: one stage.s output and the next stage.s input have different channel counts

#include "sketch/band_sum.h"
#include "sketch/crossover.h"

namespace cf {

#ifdef SKETCH_CF_CONTROL
    constexpr std::size_t k_bands = 4;
#else
    constexpr std::size_t k_bands = 3;
#endif
    using split = sketch::crossover<float, 2, 4, 4, sketch::redesign::steps>;

    auto make(const split& stage) {
        return catenae::chain(stage) | sketch::band_sum<float, 2, k_bands>{};
    }

} // namespace cf
