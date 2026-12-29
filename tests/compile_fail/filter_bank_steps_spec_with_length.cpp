// Copyright 2026 Timothy Place
//
// The static form from a spec and a length.
// @relation(CAT-FILTER-BANK-020, scope=line)
// Expect: catenae: redesign::steps takes no ramp: a filter bank that ramps is redesign::ramps

#include "catenae/filter_bank.h"

namespace cf {

    using fixed = catenae::filter_bank<float, 2, 10>;

    inline auto make(const fixed::spec_type& spec) {
#ifdef CATENAE_CF_CONTROL
        return fixed::from_spec(spec);
#else
        return fixed::from_spec(spec, 480);
#endif
    }

} // namespace cf
