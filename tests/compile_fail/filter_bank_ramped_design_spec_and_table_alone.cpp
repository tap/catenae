// Copyright 2026 Timothy Place
//
// The moving form's design that views a table, from a spec and its table with no length.
// @relation(CAT-FILTER-BANK-DESIGN-019, scope=line)
// Expect: catenae: a filter bank that ramps takes its ramp's length: write from_spec\(spec, table, ramp_frames\); 0
// jumps

#include "catenae/filter_bank_design.h"

namespace cf {

    using design = catenae::ramped_filter_bank_design<float, 31>;

    inline auto make(const design::spec_type& spec, design::filter_type::rows_type& table) {
#ifdef CATENAE_CF_CONTROL
        return design::from_spec(spec, table, 0);
#else
        return design::from_spec(spec, table);
#endif
    }

} // namespace cf
