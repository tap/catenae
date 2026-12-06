// Copyright 2026 Timothy Place
//
// A constant agc design from a table whose mean's step is 2: from_table's check fails while the
// constant is evaluated, and check_failed is not constexpr.
// @relation(CAT-AGC-DESIGN-005, scope=file)
// Expect: check_failed

#include "catenae/agc_design.h"

namespace cf {

    using design = catenae::agc_design<float, 1>;
#ifdef CATENAE_CF_CONTROL
    constexpr float k_step = 0.5f;
#else
    constexpr float k_step = 2.0f;
#endif
    constexpr design k_design = design::from_table({-2.3f, 1e-5f, 2.76f, -1.38f, k_step, 2e-3f, 8e-5f, 7e-6f, {1.0f}});

} // namespace cf


static_assert(cf::k_design.numbers().mean_step <= 1.0f, "a one-pole's step");
