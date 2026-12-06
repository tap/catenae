// Copyright 2026 Timothy Place
//
// A recursive half-band by 3: the two-path structure converts by 2. By 3 is the three-path stage,
// iir_thirdband; the four-path one catenae does not have.
// @relation(CAT-IIR-HALFBAND-003, scope=line)
// Expect: a recursive half-band converts by 2

#include "catenae/iir_halfband.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using stage =
        catenae::iir_halfband<float, 1, catenae::ratio_t<2, 1>, catenae::economy, 1, catenae::iir_phase::nonlinear>;
#else
    using stage =
        catenae::iir_halfband<float, 1, catenae::ratio_t<3, 1>, catenae::economy, 1, catenae::iir_phase::nonlinear>;
#endif
    static_assert(catenae::stage_traits<stage>::opted_in, "a stage");

} // namespace cf
