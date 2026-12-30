// Copyright 2026 Timothy Place
//
// A design past 512 bytes made with no table to view.
// @relation(CAT-FILTER-BANK-DESIGN-014, scope=line)
// Expect: catenae: a filter bank's design this large views a table its caller keeps: from_spec\(spec, table\)

#include "catenae/filter_bank_design.h"

namespace cf {

    using design = catenae::filter_bank_design<float, 31>;

    inline auto make(const design::spec_type& spec, design::rows_type& table) {
#ifdef CATENAE_CF_CONTROL
        return design::from_spec(spec, table);
#else
        return (static_cast<void>(table), design::from_spec(spec));
#endif
    }

} // namespace cf
