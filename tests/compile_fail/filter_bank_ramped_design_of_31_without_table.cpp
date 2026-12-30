// Copyright 2026 Timothy Place
//
// The moving form's design past 512 bytes made with no table to view.
// @relation(CAT-FILTER-BANK-DESIGN-014, scope=line)
// Expect: catenae: a filter bank's design this large views a table its caller keeps: from_spec\(spec, table,
// ramp_frames\)

#include "catenae/filter_bank_design.h"

namespace cf {

    using design = catenae::ramped_filter_bank_design<float, 31>;

    inline auto make(const design::spec_type& spec, design::filter_type::rows_type& table) {
#ifdef CATENAE_CF_CONTROL
        return design::from_spec(spec, table, 480);
#else
        return (static_cast<void>(table), design::from_spec(spec, 480));
#endif
    }

} // namespace cf
