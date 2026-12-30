// Copyright 2026 Timothy Place
//
// The moving form's design given to the static form's set_design().
// @relation(CAT-FILTER-BANK-020, scope=line)
// Expect: catenae: redesign::steps takes no ramp: a filter bank that ramps is redesign::ramps

#include "catenae/filter_bank.h"

namespace cf {

    using fixed = catenae::filter_bank<float, 2, 10>;

    inline void set(fixed& bank, const catenae::ramped_filter_bank_design<float, 10>& design) {
#ifdef CATENAE_CF_CONTROL
        bank.set_design(design.filter);
#else
        bank.set_design(design);
#endif
    }

} // namespace cf
