// Copyright 2026 Timothy Place
//
// A crossover of no channel.
// @relation(CAT-CROSSOVER-032, scope=line)
// Expect: catenae: a crossover has a channel or more

#include <cstddef>

#include "catenae/crossover.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_ch = 1;
#else
    constexpr std::size_t k_ch = 0;
#endif
    static_assert(sizeof(catenae::crossover<float, k_ch, 4>) > 0, "the type is formed");

} // namespace cf
