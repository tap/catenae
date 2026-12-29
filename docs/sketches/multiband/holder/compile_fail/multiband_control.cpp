// Copyright 2026 Timothy Place
//
// A stage with a control in a multiband's band.
// Alone
// Expect: sketch: a multiband carries no control: a stage in a band moves by its design

#include "catenae/gain.h"
#include "catenae/svf.h"
#include "sketch/multiband.h"

namespace cf {

    using split = sketch::crossover<float, 2, 3>;
    using trim  = catenae::gain<float, 2>;

#ifdef SKETCH_CF_CONTROL
    static_assert(sizeof(sketch::multiband_by_caller<split, trim, catenae::svf<float, 2>, trim>) > 0);
#else
    static_assert(sizeof(sketch::multiband_by_caller<split, trim,
                                                     catenae::svf<float, 2, 1, catenae::svf_control::frequency>, trim>)
                  > 0);
#endif

} // namespace cf
