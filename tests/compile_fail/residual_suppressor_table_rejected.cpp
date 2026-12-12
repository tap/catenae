// Copyright 2026 Timothy Place
//
// A constant residual suppressor design from a table whose spectra's smoothing is 1: from_table's
// check fails while the constant is evaluated, and check_failed is not constexpr.
// @relation(CAT-RESIDUAL-SUPPRESSOR-DESIGN-005, scope=line)
// Expect: check_failed

#include "catenae/residual_suppressor_design.h"

namespace cf {

    using design = catenae::residual_suppressor_design<float, 64>;
#ifdef CATENAE_CF_CONTROL
    constexpr float k_smoothing = 0.95f;
#else
    constexpr float k_smoothing = 1.0f;
#endif
    constexpr design k_design =
        design::from_table({0.01f, 1.2f, k_smoothing, 0.9f, 0.98f,       0.85f, 4.0f,  13u,  0.84f, 56u,
                            0.9f,  128u, 4.0f,        true, 0x2545F491u, 1.0f,  16.0f, 0.9f, 20u,   431u});

} // namespace cf


static_assert(cf::k_design.numbers().leakage_smoothing < 1.0f, "a smoothing");
