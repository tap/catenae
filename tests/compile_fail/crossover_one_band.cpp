// Copyright 2026 Timothy Place
//
// A crossover of one band, which splits nothing.
// @relation(CAT-CROSSOVER-DESIGN-016, scope=line)
// Expect: catenae: a crossover has two bands or more

#include <cstddef>

#include "catenae/crossover.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_bands = 2;
#else
    constexpr std::size_t k_bands = 1;
#endif
    static_assert(sizeof(catenae::crossover<float, 2, k_bands>) > 0, "the type is formed");

} // namespace cf
