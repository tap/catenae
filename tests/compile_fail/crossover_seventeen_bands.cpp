// Copyright 2026 Timothy Place
//
// A crossover of 17 bands in float, where 16 and their design are within the budget.
// @relation(CAT-CROSSOVER-DESIGN-016, scope=line)
// Expect: catenae: a crossover has at most 16 bands

#include <cstddef>

#include "catenae/crossover.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_bands = 16;
#else
    constexpr std::size_t k_bands = 17;
#endif
    static_assert(sizeof(catenae::crossover<float, 2, k_bands>) > 0, "the type is formed");

} // namespace cf
