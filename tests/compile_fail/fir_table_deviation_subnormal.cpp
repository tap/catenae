// Copyright 2026 Timothy Place
//
// A constant FIR design of any phase whose table states a subnormal deviation below 0, float's
// smallest: a constant expression reads it as it is, whatever a thread would, so from_table's check
// fails while the constant is evaluated, and check_failed is not constexpr. The control states the
// same value above 0, which is a deviation.
// @relation(CAT-FIR-DESIGN-006, scope=line)
// Expect: check_failed

#include <array>
#include <limits>

#include "catenae/fir_design.h"

namespace cf {

    using design = catenae::fir_any_design<float, 3>;
#ifdef CATENAE_CF_CONTROL
    constexpr catenae::stage_latency k_latency = {-0.25f, std::numeric_limits<float>::denorm_min()};
#else
    constexpr catenae::stage_latency k_latency = {-0.25f, -std::numeric_limits<float>::denorm_min()};
#endif
    constexpr std::array<float, 3> k_taps   = {1.0f, 0.25f, -0.25f};
    constexpr design               k_design = design::from_table(k_taps, k_latency);

} // namespace cf


static_assert(cf::k_design.latency().deviation > 0.0f, "the deviation stated");
