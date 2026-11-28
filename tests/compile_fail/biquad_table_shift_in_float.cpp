// Copyright 2026 Timothy Place and the catenae contributors
// A constant float biquad design from a table with a gain shift: only a fixed-point design's
// output is its last joint times 2^k, so from_table's check fails while the constant is
// evaluated, and check_failed is not constexpr.
// Verifies CAT-BIQUAD-DESIGN-009.
// Expect: check_failed
#include "catenae/biquad_design.h"

namespace cf {
    using design = catenae::biquad_design<float, 1>;
#ifdef CATENAE_CF_CONTROL
    constexpr int k_shift = 0;
#else
    constexpr int k_shift = 1;
#endif
    constexpr design k_design = design::from_table(design::table_type{{{0.25f, 0.5f, 0.25f, -0.5f, 0.25f}}},
                                                   {1.0f, 0.5f, 100, 50, 0.0f}, k_shift);
} // namespace cf

static_assert(cf::k_design.gain_shift() == 0, "a floating design has no gain shift");
