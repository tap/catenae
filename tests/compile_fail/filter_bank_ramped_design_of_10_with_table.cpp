// Copyright 2026 Timothy Place
//
// The moving form's design that holds its sections made with a table, which it would not read.
// @relation(CAT-FILTER-BANK-DESIGN-014, scope=line)
// Expect: catenae: a filter bank's design this small holds its sections: from_spec\(spec, ramp_frames\)

#include "catenae/filter_bank_design.h"

namespace cf {

    using design = catenae::ramped_filter_bank_design<float, 10>;

    inline auto make(const design::spec_type& spec, design::filter_type::rows_type& table) {
#ifdef CATENAE_CF_CONTROL
        return (static_cast<void>(table), design::from_spec(spec, 480));
#else
        return design::from_spec(spec, table, 480);
#endif
    }

} // namespace cf
