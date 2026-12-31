// Copyright 2026 Timothy Place
//
// A spec of 17 bands, one more than a crossover has at any order.
// @relation(CAT-CROSSOVER-DESIGN-016, scope=line)
// Expect: catenae: a crossover has at most 16 bands

#include <cstddef>

#include "catenae/crossover_design.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_bands = 16;
#else
    constexpr std::size_t k_bands = 17;
#endif
    static_assert(sizeof(catenae::crossover_spec<float, k_bands>) > 0, "the type is formed");

} // namespace cf
