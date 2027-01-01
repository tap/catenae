// Copyright 2026 Timothy Place
//
// A constant linear-phase FIR design from a table that is symmetric but for a subnormal, float's
// smallest at one end and 0 at the other: the taps are compared by their bits, in a constant as on
// any thread, so from_table's check fails while the constant is evaluated, and check_failed is not
// constexpr. The control has the subnormal at both ends.
// @relation(CAT-FIR-DESIGN-006, scope=line)
// Expect: check_failed

#include <array>
#include <limits>

#include "catenae/fir_design.h"

namespace cf {

    using design = catenae::fir_design<float, 3>;

    constexpr float k_tiny = std::numeric_limits<float>::denorm_min();
#ifdef CATENAE_CF_CONTROL
    constexpr std::array<float, 3> k_taps = {k_tiny, 0.5f, k_tiny};
#else
    constexpr std::array<float, 3> k_taps = {k_tiny, 0.5f, 0.0f};
#endif
    constexpr design k_design = design::from_table(k_taps);

} // namespace cf


static_assert(cf::k_design.table()[1] > 0.0f, "a symmetric table");
