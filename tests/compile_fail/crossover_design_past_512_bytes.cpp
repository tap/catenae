// Copyright 2026 Timothy Place
//
// The static form in double at order 8 of 14 bands, whose words alone are 520 bytes; 13 are within the
// 512 bytes of a configuration.
// @relation(CAT-CROSSOVER-032, scope=line)
// Expect: catenae: a crossover's design is at most 512 bytes: fewer bands, a lower order, or float

#include <cstddef>

#include "catenae/crossover.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_bands = 13;
#else
    constexpr std::size_t k_bands = 14;
#endif
    static_assert(sizeof(catenae::crossover<double, 1, k_bands, 8, catenae::redesign::steps>) > 0,
                  "the type is formed");

} // namespace cf
