// Copyright 2026 Timothy Place
//
// A constant svf design from a table whose section has no damping (k = 0): from_table's check
// fails while the constant is evaluated, and check_failed is not constexpr.
// @relation(CAT-SVF-DESIGN-021, scope=line)
// Expect: check_failed

#include "catenae/svf_design.h"

namespace cf {

    using design = catenae::svf_design<float, 1>;
#ifdef CATENAE_CF_CONTROL
    constexpr float k_k = 1.0f;
#else
    constexpr float k_k = 0.0f;
#endif
    constexpr design k_design =
        design::from_table(design::table_type{{{0.5f, k_k, 0.0f, 0.0f, 1.0f}}}, {1.0f, 0.5f, 100, 20, 1e-30f});

} // namespace cf


static_assert(cf::k_design.rows()[0][0] > 0.0f, "a damped table");
