// Copyright 2026 Timothy Place
//
// The static form of a larger design, from a spec, its table and a length.
// @relation(CAT-FILTER-BANK-020, scope=line)
// Expect: catenae: redesign::steps takes no ramp: a filter bank that ramps is redesign::ramps

#include "catenae/filter_bank.h"

namespace cf {

    using fixed = catenae::filter_bank<float, 2, 31>;

    inline auto make(const fixed::spec_type& spec, fixed::design_type::rows_type& table) {
#ifdef CATENAE_CF_CONTROL
        return fixed::from_spec(spec, table);
#else
        return fixed::from_spec(spec, table, 480);
#endif
    }

} // namespace cf
