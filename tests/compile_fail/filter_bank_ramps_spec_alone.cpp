// Copyright 2026 Timothy Place
//
// The moving form from a spec with no length: what a reader of the static form writes first.
// @relation(CAT-FILTER-BANK-DESIGN-019, scope=line)
// Expect: catenae: a filter bank that ramps takes its ramp's length: write from_spec\(spec, ramp_frames\)

#include "catenae/filter_bank.h"

namespace cf {

    using moving = catenae::filter_bank<float, 2, 10, 1, catenae::redesign::ramps>;

    inline auto make(const moving::spec_type& spec) {
#ifdef CATENAE_CF_CONTROL
        return moving::from_spec(spec, 0);
#else
        return moving::from_spec(spec);
#endif
    }

} // namespace cf
