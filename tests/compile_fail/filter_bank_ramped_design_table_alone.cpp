// Copyright 2026 Timothy Place
//
// The moving form's design from a table with no length.
// @relation(CAT-FILTER-BANK-DESIGN-019, scope=line)
// Expect: catenae: a filter bank that ramps takes its ramp's length: write from_table\(sections, numbers,
// ramp_frames\); 0 jumps

#include "catenae/filter_bank_design.h"

namespace cf {

    using design = catenae::ramped_filter_bank_design<float, 10>;

    inline auto make(const design::table_type& table) {
#ifdef CATENAE_CF_CONTROL
        return design::from_table(table.sections, table.numbers, 0);
#else
        return design::from_table(table.sections, table.numbers);
#endif
    }

} // namespace cf
