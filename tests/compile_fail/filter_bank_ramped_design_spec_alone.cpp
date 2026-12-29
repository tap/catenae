// Copyright 2026 Timothy Place
//
// The moving form's design from a spec with no length.
// @relation(CAT-FILTER-BANK-DESIGN-019, scope=line)
// Expect: catenae: a filter bank that ramps takes its ramp's length: write from_spec\(spec, ramp_frames\)

#include "catenae/filter_bank_design.h"

namespace cf {

    using design = catenae::ramped_filter_bank_design<float, 10>;

    inline auto make(const design::spec_type& spec) {
#ifdef CATENAE_CF_CONTROL
        return design::from_spec(spec, 0);
#else
        return design::from_spec(spec);
#endif
    }

} // namespace cf
