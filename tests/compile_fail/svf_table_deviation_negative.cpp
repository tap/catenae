// Copyright 2026 Timothy Place
//
// A constant svf design whose table states a deviation below 0: from_table's check fails while the
// constant is evaluated, and check_failed is not constexpr. The control states the same distance
// above 0, which is a deviation.
// @relation(CAT-SVF-DESIGN-021, scope=line)
// Expect: check_failed

#include "catenae/svf_design.h"

namespace cf {

    using design = catenae::svf_design<float, 1>;
#ifdef CATENAE_CF_CONTROL
    constexpr float k_deviation = 0.5f;
#else
    constexpr float k_deviation = -0.5f;
#endif
    constexpr design k_design =
        design::from_table(design::table_type{{{0.5f, 1.0f, 0.0f, 0.0f, 1.0f}}}, {1.0f, k_deviation, 100, 20, 1e-30f});

} // namespace cf


static_assert(cf::k_design.latency().deviation > 0.0f, "the deviation stated");
