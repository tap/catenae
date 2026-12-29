// Copyright 2026 Timothy Place
//
// A constant design from a table whose corner is one float above the highest a crossover takes:
// from_table's check fails while the constant is evaluated, and check_failed is not constexpr. The
// control is the highest corner itself, its g by the library's fit of the tangent, which reads a
// fraction of Nyquist.
// @relation(CAT-CROSSOVER-DESIGN-012, scope=line)
// Expect: check_failed

#include "catenae/crossover_design.h"
#include "catenae/svf_controlled_design.h"

namespace cf {

    using design = catenae::crossover_design<float, 2>;

    constexpr float k_highest = catenae::crossover_max_frequency<float>;
    constexpr float k_next    = k_highest + 0x1p-25f;
    static_assert(k_next > k_highest, "the next float");
#ifdef CATENAE_CF_CONTROL
    constexpr float k_corner = k_highest;
#else
    constexpr float k_corner = k_next;
#endif
    constexpr design k_design = design::from_table({catenae::svf_fit_g(2.0f * k_corner)}, {4.0f, 0.5f, 100, 50, 0.0f});

} // namespace cf


static_assert(cf::k_design.g()[0] > 31.0f, "the highest corner's");
