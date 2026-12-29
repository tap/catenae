// Copyright 2026 Timothy Place
//
// The moving form from a filter with no length.
// @relation(CAT-FILTER-BANK-DESIGN-019, scope=line)
// Expect: catenae: a filter bank that ramps takes its ramp's length: write \{filter, ramp_frames\}; 0 jumps

#include "catenae/filter_bank.h"

namespace cf {

    using moving = catenae::filter_bank<float, 2, 10, 1, catenae::redesign::ramps>;

    inline auto make(const moving::filter_type& filter) {
#ifdef CATENAE_CF_CONTROL
        return moving(filter, 0);
#else
        return moving(filter);
#endif
    }

} // namespace cf
