// Copyright 2026 Timothy Place
//
// A constant meter of a coefficient of 0.75, which no time constant of a frame or more has: from_table's
// check fails while the constant is evaluated, and check_failed is not constexpr.
// @relation(CAT-BAND-METER-009, scope=line)
// Expect: check_failed

#include "catenae/band_meter.h"

namespace cf {

    using design = catenae::band_meter_design<float, 1>;

    /// One section's words, its last two derived as the designer derives them.
    constexpr catenae::band_section<float> section(float g, float k) {
        return {g, k, k, 1.0f / (1.0f + g * (g + k)), g * (1.0f / (1.0f + g * (g + k)))};
    }

#ifdef CATENAE_CF_CONTROL
    constexpr float k_step = 0.0078125f;
#else
    constexpr float k_step = 0.75f;
#endif
    constexpr design::bank_type k_bank   = design::bank_type::from_table({{section(0.05f, 0.5f)}}, {});
    constexpr design            k_design = design::from_table(k_bank, k_step);
    static_assert(k_design.coefficient() > 0.0f, "read");

} // namespace cf
