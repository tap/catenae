// Copyright 2026 Timothy Place
//
// A crossover's design in Q4.27 at order 2, 12 dB an octave.
// @relation(CAT-CROSSOVER-DESIGN-016, scope=line)
// Expect: catenae: a crossover in Q4.27 is of order 4 or 8, 24 or 48 dB an octave: the library has no other there yet
// Never: catenae: a crossover is of order 4 or 8

#include <cstddef>

#include "catenae/crossover_design.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_order = 4;
#else
    constexpr std::size_t k_order = 2;
#endif
    static_assert(sizeof(catenae::crossover_design<catenae::q4_27, 3, k_order>) > 0, "the type is formed");

} // namespace cf
