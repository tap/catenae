// Copyright 2026 Timothy Place and the catenae contributors
// A guard band filter at a type that is not one of the four profiles: its order is not named.
// Verifies CAT-GUARD-BAND-002.
// Expect: a profile is super_economy, economy, balanced or transparent
#include "catenae/guard_band.h"

namespace cf {
    struct loud {
        static constexpr unsigned       attenuation_db = 90;
        static constexpr catenae::ratio passband{1, 3};
    };
#ifdef CATENAE_CF_CONTROL
    using stage = catenae::guard_band<float, 2, catenae::half_band_kind::fir, catenae::balanced>;
#else
    using stage = catenae::guard_band<float, 2, catenae::half_band_kind::fir, loud>;
#endif
    static_assert(catenae::stage_traits<stage>::opted_in, "a stage");
} // namespace cf
