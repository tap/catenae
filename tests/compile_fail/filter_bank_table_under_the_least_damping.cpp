// Copyright 2026 Timothy Place
//
// A constant design from a table one of whose sections has a damping under 1/100: from_table's check fails
// while the constant is evaluated, and check_failed is not constexpr.
// @relation(CAT-FILTER-BANK-DESIGN-016, CAT-FILTER-BANK-DESIGN-017, scope=line)
// Expect: check_failed

#include "catenae/filter_bank_design.h"

namespace cf {

    using design = catenae::filter_bank_design<float, 2>;

    /// One section's words, its last two derived as the designer derives them.
    constexpr catenae::band_section<float> section(float g, float k) {
        return {g, k, k, 1.0f / (1.0f + g * (g + k)), g * (1.0f / (1.0f + g * (g + k)))};
    }

#ifdef CATENAE_CF_CONTROL
    constexpr float k_damping = 0.0101f;
#else
    constexpr float k_damping = 0.0099f;
#endif
    constexpr design k_design = design::from_table({{section(0.05f, 0.5f), section(0.1f, k_damping)}}, {});
    static_assert(k_design.section(1, 0).k > 0.01f, "read");

} // namespace cf
