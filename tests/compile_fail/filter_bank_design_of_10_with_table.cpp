// Copyright 2026 Timothy Place
//
// A design that holds its sections made with a table, which it would not read.
// @relation(CAT-FILTER-BANK-DESIGN-014, scope=line)
// Expect: catenae: a filter bank's design this small holds its sections: from_spec\(spec\)

#include "catenae/filter_bank_design.h"

namespace cf {

    using design = catenae::filter_bank_design<float, 10>;

    inline auto make(const design::spec_type& spec, design::rows_type& table) {
#ifdef CATENAE_CF_CONTROL
        return (static_cast<void>(table), design::from_spec(spec));
#else
        return design::from_spec(spec, table);
#endif
    }

} // namespace cf
