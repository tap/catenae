// Copyright 2026 Timothy Place
//
// A filter alone given to the moving form's set_design().
// @relation(CAT-FILTER-BANK-DESIGN-019, scope=line)
// Expect: catenae: a filter bank that ramps takes its ramp's length: write \{filter, ramp_frames\}; 0 jumps

#include "catenae/filter_bank.h"

namespace cf {

    using moving = catenae::filter_bank<float, 2, 10, 1, catenae::redesign::ramps>;

    inline void set(moving& bank, const moving::filter_type& filter) {
#ifdef CATENAE_CF_CONTROL
        bank.set_design({filter, 0});
#else
        bank.set_design(filter);
#endif
    }

} // namespace cf
