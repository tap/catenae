// Copyright 2026 Timothy Place
//
// A constant q31 agc design from a table whose most gain is 4 bits, which Q4.27 cannot apply:
// from_table's check fails while the constant is evaluated, and check_failed is not constexpr.
// @relation(CAT-AGC-DESIGN-008, scope=line)
// Expect: check_failed

#include "catenae/agc_design.h"

namespace cf {

    using design = catenae::agc_design<catenae::q31, 1>;
#ifdef CATENAE_CF_CONTROL
    constexpr std::int32_t k_most = 67108863; // 4 bits less a unit of Q8.24
#else
    constexpr std::int32_t k_most = 67108864; // 4 bits
#endif
    constexpr design k_design = design::from_table(
        {-55732705, 22517998137u, k_most, -33439623, 4294519927u, 4286028762u, 4294609397u, 4294938663u, {16384u}});

} // namespace cf


static_assert(cf::k_design.numbers().max_gain < 67108864, "below 4 bits");
