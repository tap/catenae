// Copyright 2026 Timothy Place
//
// The moving form of a larger design, from a spec and its table with no length.
// @relation(CAT-FILTER-BANK-DESIGN-019, scope=line)
// Expect: catenae: a filter bank that ramps takes its ramp's length: write from_spec\(spec, table, ramp_frames\); 0
// jumps

#include "catenae/filter_bank.h"

namespace cf {

    using moving = catenae::filter_bank<float, 2, 31, 1, catenae::redesign::ramps>;

    inline auto make(const moving::spec_type& spec, moving::filter_type::rows_type& table) {
#ifdef CATENAE_CF_CONTROL
        return moving::from_spec(spec, table, 0);
#else
        return moving::from_spec(spec, table);
#endif
    }

} // namespace cf
