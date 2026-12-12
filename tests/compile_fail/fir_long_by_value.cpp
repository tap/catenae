// Copyright 2026 Timothy Place
//
// from_spec(spec) for a design too long to hold by value: it is a table, written into the caller's.
// @relation(CAT-FIR-DESIGN-003, scope=line)
// Expect: a design this long is a table

#include "catenae/fir_design.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using design = catenae::fir_design<float, 128>;
#else
    using design = catenae::fir_design<float, 129>;
#endif
    inline bool designs() noexcept {
        return design::from_spec(catenae::fir_lowpass{0.1, 60.0}).has_value();
    }

} // namespace cf
