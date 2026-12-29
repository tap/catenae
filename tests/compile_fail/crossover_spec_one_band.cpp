// Copyright 2026 Timothy Place
//
// A spec of one band, which has no crossover and so no frequency.
// @relation(CAT-CROSSOVER-DESIGN-016, scope=line)
// Expect: catenae: a crossover has two bands or more

#include <cstddef>

#include "catenae/crossover_design.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_bands = 2;
#else
    constexpr std::size_t k_bands = 1;
#endif
    static_assert(sizeof(catenae::crossover_spec<float, k_bands>) > 0, "the type is formed");

} // namespace cf
