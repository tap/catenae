// Copyright 2026 Timothy Place
//
// A stage with a control in a band, no band held back: a multiband carries no control, whichever way it
// aligns.
// @relation(CAT-MULTIBAND-004, CAT-CONTROL-008, scope=line)
// Expect: catenae: a multiband carries no control: a stage in a band moves by its design, between calls
// Never: catenae: (each_band|one stage|a multiband( has| carries no key| aligns|'s))

#include "catenae/gain.h"
#include "catenae/multiband.h"
#include "catenae/svf.h"

namespace cf {

    using split = catenae::crossover<float, 2, 3>;
    using trim  = catenae::gain<float, 2>;
#ifdef CATENAE_CF_CONTROL
    using band = catenae::svf<float, 2>;
#else
    using band = catenae::svf<float, 2, 1, catenae::svf_control::frequency>;
#endif

    static_assert(sizeof(catenae::multiband_by_caller<split, trim, band, trim>) != 0, "the type is formed");

} // namespace cf
