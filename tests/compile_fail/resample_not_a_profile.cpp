// Copyright 2026 Timothy Place
//
// A stage whose profile is not one of the four: there is no design to name.
// @relation(CAT-RESAMPLE-004, scope=file)
// Expect: a profile is super_economy, economy, balanced or transparent

#include "catenae/resample.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using stage = catenae::up3<float, 2, catenae::transparent>;
#else
    using stage = catenae::up3<float, 2, float>;
#endif
    static_assert(catenae::stage_traits<stage>::opted_in, "a stage");

} // namespace cf
