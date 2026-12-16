// Copyright 2026 Timothy Place
//
// A howl guard on the coupled Kalman core, whose uncertainty does not fall with alike references.
// @relation(CAT-CANCELLER-061, scope=line)
// Expect: a howl guard reads the Kalman core's uncertainty: a canceller with one is kalman

#include "catenae/canceller.h"

namespace cf {

    using guard_t = catenae::howl_guard<float, 1>;
#ifdef CATENAE_CF_CONTROL
    using core_t = catenae::kalman;
#else
    using core_t = catenae::coupled_kalman;
#endif

    static_assert(sizeof(catenae::canceller<float, 2, 1, 64, 2, core_t, catenae::no_prewhitening, guard_t>) > 0,
                  "the type is formed");

} // namespace cf
