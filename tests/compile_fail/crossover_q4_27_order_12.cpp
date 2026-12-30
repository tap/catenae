// Copyright 2026 Timothy Place
//
// A crossover in Q4.27 at order 12: the message says which orders that format has, and prints once.
// @relation(CAT-CROSSOVER-DESIGN-016, scope=line)
// Expect: catenae: a crossover in Q4.27 is of order 4 or 8, 24 or 48 dB an octave: the library has no other there yet
// Never: catenae: a crossover is of order 4 or 8

#include <cstddef>

#include "catenae/crossover.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_order = 8;
#else
    constexpr std::size_t k_order = 12;
#endif
    static_assert(sizeof(catenae::crossover<catenae::q4_27, 2, 4, k_order>) > 0, "the type is formed");

} // namespace cf
