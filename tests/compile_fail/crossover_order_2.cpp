// Copyright 2026 Timothy Place
//
// A crossover of order 2, a legal order whose tree has another shape: the library does not have it
// yet, and the message says which it has.
// @relation(CAT-CROSSOVER-DESIGN-016, scope=line)
// Expect: catenae: a crossover is of order 4 or 8, 24 or 48 dB an octave: the library has no other yet
// Never: order is 1 to 16

#include <cstddef>

#include "catenae/crossover.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_order = 4;
#else
    constexpr std::size_t k_order = 2;
#endif
    static_assert(sizeof(catenae::crossover<float, 2, 4, k_order, catenae::redesign::steps>) > 0, "the type is formed");

} // namespace cf
