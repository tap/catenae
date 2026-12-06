// Copyright 2026 Timothy Place
//
// A recursive third-band by 2: the three-path structure converts by 3. By 2 is the two-path
// stage, iir_halfband.
// @relation(CAT-IIR-THIRDBAND-003, scope=line)
// Expect: a recursive third-band converts by 3

#include "catenae/iir_thirdband.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using stage =
        catenae::iir_thirdband<float, 1, catenae::ratio_t<3, 1>, catenae::economy, 1, catenae::iir_phase::nonlinear>;
#else
    using stage =
        catenae::iir_thirdband<float, 1, catenae::ratio_t<2, 1>, catenae::economy, 1, catenae::iir_phase::nonlinear>;
#endif
    static_assert(catenae::stage_traits<stage>::opted_in, "a stage");

} // namespace cf
