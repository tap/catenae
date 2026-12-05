// Copyright 2026 Timothy Place
//
// A near-linear recursive third-band: the stage's signature has the phase, and only the nonlinear
// form is written so far (PLAN.md 10, CT).
// Verifies CAT-IIR-THIRDBAND-003.
// Expect: a recursive third-band is iir_phase::nonlinear

#include "catenae/iir_thirdband.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using stage = catenae::iir_up3<float, 2, catenae::economy, 1, catenae::iir_phase::nonlinear>;
#else
    using stage = catenae::iir_up3<float, 2, catenae::economy, 1, catenae::iir_phase::near_linear>;
#endif
    static_assert(catenae::stage_traits<stage>::opted_in, "a stage");

} // namespace cf
