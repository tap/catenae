// Copyright 2026 Timothy Place
//
// A howl guard on a canceller without a shadow, whose ratio it reads.
// @relation(CAT-CANCELLER-046, scope=line)
// Expect: a howl guard reads the shadow ratio

#include <cstddef>

#include "cancellers/howl_detector.h"
#include "catenae/canceller.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_shadow = 1;
#else
    constexpr std::size_t k_shadow = 0;
#endif

    using guard_t = catenae::howl_guard<float, 1, catenae_test::mutap_detector<float>>;

    static_assert(
        sizeof(catenae::canceller<float, 1, 1, 64, 2, catenae::kalman, catenae::no_prewhitening, guard_t, k_shadow>)
            > 0,
        "the type is formed");

} // namespace cf
