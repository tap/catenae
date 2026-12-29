// Copyright 2026 Timothy Place
//
// The moving form in double at order 8 of 13 bands: its ramp's length takes it past the 512 bytes the
// static form's 13 are within, where a std::size_t is 64 bits.
// Requires: CMAKE_SIZEOF_VOID_P=8
// @relation(CAT-CROSSOVER-032, scope=line)
// Expect: catenae: a crossover's design is at most 512 bytes: fewer bands, a lower order, or float

#include <cstddef>

#include "catenae/crossover.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_bands = 12;
#else
    constexpr std::size_t k_bands = 13;
#endif
    static_assert(sizeof(catenae::crossover<double, 1, k_bands, 8, catenae::redesign::ramps>) > 0,
                  "the type is formed");

} // namespace cf
