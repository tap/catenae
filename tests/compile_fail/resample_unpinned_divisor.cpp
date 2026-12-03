// Copyright 2026 Timothy Place and the catenae contributors
// An up2 at a design divisor no profile pins (the divisors within a family are 1, 2, 3, 4, 6, 8
// and 12): the stage does not exist.
// Verifies CAT-RESAMPLE-004.
// Expect: the profile pins no design at this band and design divisor
#include "catenae/resample.h"

namespace cf {
#ifdef CATENAE_CF_CONTROL
    using stage = catenae::up2<float, 2, catenae::economy, 12>;
#else
    using stage = catenae::up2<float, 2, catenae::economy, 5>;
#endif
    static_assert(catenae::stage_traits<stage>::opted_in, "a stage");
} // namespace cf
