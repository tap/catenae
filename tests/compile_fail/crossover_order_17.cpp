// Copyright 2026 Timothy Place
//
// A crossover's design at order 17, past the highest there is.
// @relation(CAT-CROSSOVER-DESIGN-016, scope=line)
// Expect: catenae: a crossover's order is 1 to 16
// Never: the library has no other yet

#include <cstddef>

#include "catenae/crossover_design.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_order = 8;
#else
    constexpr std::size_t k_order = 17;
#endif
    static_assert(sizeof(catenae::crossover_design<float, 4, k_order>) > 0, "the type is formed");

} // namespace cf
