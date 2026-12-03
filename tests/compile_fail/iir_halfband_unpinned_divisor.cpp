// Copyright 2026 Timothy Place and the catenae contributors
// A recursive half-band at a design divisor the generated designs do not cover (1, 2, 4 and 8):
// the stage does not exist.
// Verifies CAT-IIR-HALFBAND-003.
// Expect: a recursive half-band's design divisor is 1, 2, 4 or 8
#include "catenae/iir_halfband.h"

namespace cf {
#ifdef CATENAE_CF_CONTROL
    using stage = catenae::iir_down2<float, 2, catenae::economy, 8>;
#else
    using stage = catenae::iir_down2<float, 2, catenae::economy, 3>;
#endif
    static_assert(catenae::stage_traits<stage>::opted_in, "a stage");
} // namespace cf
