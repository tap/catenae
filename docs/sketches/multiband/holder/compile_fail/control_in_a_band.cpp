// Copyright 2026 Timothy Place
//
// A stage with a control in a band.
// Alone
// Expect: sketch: each_band<> carries no control: a stage in a band moves by its design

#include "catenae/gain.h"
#include "catenae/svf.h"
#include "sketch/each_band.h"

namespace cf {

    using catenae::operator|;

#ifdef SKETCH_CF_CONTROL
    static_assert(sizeof(sketch::each_band_by_caller<catenae::gain<float, 1>, catenae::svf<float, 1>>) > 0);
#else
    static_assert(sizeof(sketch::each_band_by_caller<catenae::gain<float, 1>,
                                                     catenae::svf<float, 1, 1, catenae::svf_control::frequency>>)
                  > 0);
#endif

} // namespace cf
