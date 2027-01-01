// Copyright 2026 Timothy Place
//
// A constant filter bank design whose table states a residue below 0: from_table's check fails while
// the constant is evaluated, and check_failed is not constexpr. The control states the same
// magnitude above 0, which is a residue.
// @relation(CAT-FILTER-BANK-DESIGN-016, CAT-FILTER-BANK-DESIGN-017, scope=line)
// Expect: check_failed

#include "catenae/filter_bank_design.h"

namespace cf {

    using design = catenae::filter_bank_design<float, 1>;

    /// One section's words, its last two derived as the designer derives them.
    constexpr catenae::band_section<float> section(float g, float k) {
        return {g, k, k, 1.0f / (1.0f + g * (g + k)), g * (1.0f / (1.0f + g * (g + k)))};
    }

#ifdef CATENAE_CF_CONTROL
    constexpr float k_residue = 1e-30f;
#else
    constexpr float k_residue = -1e-30f;
#endif
    constexpr design k_design = design::from_table({{section(0.05f, 0.5f)}}, {1.0f, 0.5f, 100, 20, k_residue});

} // namespace cf


static_assert(cf::k_design.flush_residue() > 0.0f, "the residue stated");
