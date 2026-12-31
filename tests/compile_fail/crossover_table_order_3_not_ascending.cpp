// Copyright 2026 Timothy Place
//
// A constant design of order 3, whose Butterworth has a real pole, from a table whose second g is under
// its first: from_table's check fails while the constant is evaluated, and check_failed is not constexpr.
// @relation(CAT-CROSSOVER-DESIGN-012, scope=line)
// Expect: check_failed

#include "catenae/crossover_design.h"

namespace cf {

    using design = catenae::crossover_design<double, 3, 3>;

#ifdef CATENAE_CF_CONTROL
    constexpr double k_second = 0.3;
#else
    constexpr double k_second = 0.1;
#endif
    constexpr design k_design = design::from_table({0.2, k_second}, {4.0f, 0.5f, 100, 50, 0.0f});

} // namespace cf


static_assert(cf::k_design.g()[1] > 0.0, "a corner");
