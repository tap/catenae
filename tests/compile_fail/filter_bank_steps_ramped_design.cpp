// Copyright 2026 Timothy Place
//
// The static form from the moving form's design.
// @relation(CAT-FILTER-BANK-020, scope=line)
// Expect: catenae: redesign::steps takes no ramp: a filter bank that ramps is redesign::ramps

#include "catenae/filter_bank.h"

namespace cf {

    using fixed = catenae::filter_bank<float, 2, 10>;

    inline auto make(const catenae::ramped_filter_bank_design<float, 10>& design) {
#ifdef CATENAE_CF_CONTROL
        return fixed(design.filter);
#else
        return fixed(design);
#endif
    }

} // namespace cf
