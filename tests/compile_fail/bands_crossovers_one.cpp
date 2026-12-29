// Copyright 2026 Timothy Place
//
// crossover_frequencies() of one band, which has no neighbour and so no edge.
// @relation(CAT-BANDS-013, scope=line)
// Expect: catenae: crossover_frequencies\(\): two bands or more

#include "catenae/bands.h"

namespace cf {

    constexpr catenae::bands<double, 1> k_one{{1000.0}, {1.0}};
    constexpr catenae::bands<double, 2> k_two{{1000.0, 2000.0}, {1.0, 1.0}};
    static_assert(k_one.size == 1 && k_two.size == 2, "one band, and two");
#ifdef CATENAE_CF_CONTROL
    constexpr auto k_list = catenae::crossover_frequencies(k_two);
#else
    constexpr auto k_list = catenae::crossover_frequencies(k_one);
#endif

} // namespace cf


static_assert(sizeof(cf::k_list) != 0, "a list");
