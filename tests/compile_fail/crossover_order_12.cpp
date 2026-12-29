// Copyright 2026 Timothy Place
//
// A crossover's design at order 12, a legal order whose tree is the one of orders 4 and 8: the library
// does not have it yet, and the message says which it has.
// @relation(CAT-CROSSOVER-DESIGN-016, scope=line)
// Expect: catenae: a crossover is of order 4 or 8, 24 or 48 dB an octave: the library has no other yet
// Never: order is 1 to 16

#include <cstddef>

#include "catenae/crossover_design.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_order = 8;
#else
    constexpr std::size_t k_order = 12;
#endif
    static_assert(sizeof(catenae::crossover_design<float, 4, k_order>) > 0, "the type is formed");

} // namespace cf
