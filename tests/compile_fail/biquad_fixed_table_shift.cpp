// Copyright 2026 Timothy Place and the catenae contributors
// A constant q31 biquad design from a table with a gain shift of 4: a fixed-point design's shift
// is 0 to 3, so from_table's check fails while the constant is evaluated, and check_failed is
// not constexpr.
// Verifies CAT-BIQUAD-DESIGN-009.
// Expect: check_failed
#include <cstdint>

#include "catenae/biquad_design.h"

namespace cf {
    using design                 = catenae::biquad_design<catenae::q31, 1>;
    constexpr std::int32_t k_one = std::int32_t{1} << 30;
#ifdef CATENAE_CF_CONTROL
    constexpr int k_shift = 3;
#else
    constexpr int k_shift = 4;
#endif
    constexpr design k_design =
        design::from_table(design::table_type{{{k_one / 4, k_one / 2, k_one / 4, -k_one / 2, k_one / 4}}},
                           {1.0f, 0.5f, 100, 50, 0.0f}, k_shift);
} // namespace cf

static_assert(cf::k_design.gain_shift() <= 3, "a fixed-point design's shift is 0 to 3");
