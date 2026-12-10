// Copyright 2026 Timothy Place
//
// A constant canceller design from a table whose transition is past 1: from_table's check fails
// while the constant is evaluated, and check_failed is not constexpr.
// @relation(CAT-CANCELLER-DESIGN-006, scope=line)
// Expect: check_failed

#include "catenae/canceller_design.h"

namespace cf {

    using design = catenae::canceller_design<float, 1, 1, 64>;
#ifdef CATENAE_CF_CONTROL
    constexpr float k_transition = 0.9995f;
#else
    constexpr float k_transition = 1.5f;
#endif
    constexpr design k_design =
        design::from_table({k_transition, 0.9f, 1.0f, 1.0f,  1e-12f, 0.0f, 0.0f, 0.0f,   0.0f, 0u, true,
                            true,         0.9f, 20u,  16.0f, 0.0f,   24u,  375u, 0.999f, 2.0f, 56u});

} // namespace cf


static_assert(cf::k_design.numbers().transition <= 1.0f, "a transition");
