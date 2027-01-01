// Copyright 2026 Timothy Place
//
// A constant crossover design whose table states a deviation below 0: from_table's check fails
// while the constant is evaluated, and check_failed is not constexpr. The control states the same
// distance above 0, which is a deviation.
// @relation(CAT-CROSSOVER-DESIGN-012, scope=line)
// Expect: check_failed

#include "catenae/crossover_design.h"

namespace cf {

    using design = catenae::crossover_design<float, 2>;
#ifdef CATENAE_CF_CONTROL
    constexpr float k_deviation = 0.5f;
#else
    constexpr float k_deviation = -0.5f;
#endif
    constexpr design k_design = design::from_table({0.25f}, {4.0f, k_deviation, 100, 50, 0.0f});

} // namespace cf


static_assert(cf::k_design.latency().deviation > 0.0f, "the deviation stated");
