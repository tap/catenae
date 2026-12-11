// Copyright 2026 Timothy Place
//
// A howl guard on the NLMS core, which has no uncertainty for it to read.
// @relation(CAT-CANCELLER-046, scope=line)
// Expect: a howl guard reads the Kalman core's uncertainty

#include "cancellers/howl_detector.h"
#include "catenae/canceller.h"

namespace cf {

    using guard_t = catenae::howl_guard<float, 1, catenae_test::mutap_detector<float>>;
#ifdef CATENAE_CF_CONTROL
    using core_t = catenae::kalman;
#else
    using core_t = catenae::nlms;
#endif

    static_assert(sizeof(catenae::canceller<float, 1, 1, 64, 2, core_t, catenae::no_prewhitening, guard_t>) > 0,
                  "the type is formed");

} // namespace cf
