// Copyright 2026 Timothy Place and the catenae contributors
// bridge at something that is not one of the four profiles: there is no custom design.
// Verifies CAT-BRIDGE-004.
// Expect: a profile is super_economy, economy, balanced or transparent
#include "catenae/bridge.h"

namespace cf {
    struct my_profile {
        static constexpr unsigned attenuation_db = 90;
    };
#ifdef CATENAE_CF_CONTROL
    using stage = catenae::basic_bridge<float, 1, catenae::ratio_t<147, 160>, catenae::balanced>;
#else
    using stage = catenae::basic_bridge<float, 1, catenae::ratio_t<147, 160>, my_profile>;
#endif
    static_assert(catenae::stage_traits<stage>::opted_in, "a stage");
} // namespace cf
