// Copyright 2026 Timothy Place

// The ramping form's design made of the static form's alone.
// Expect: a filter bank that ramps takes its ramp.s length: write \{filter, ramp_frames\}; 0 jumps

#include "sketch/filter_bank.h"

namespace cf {

    using moving_t = sketch::filter_bank<float, 1, 10, 1, sketch::redesign::ramps>;

    constexpr moving_t::design_type design_of(const moving_t::filter_type& filter) {
#ifdef CATENAE_CF_CONTROL
        return moving_t::design_type{filter, 480};
#else
        return moving_t::design_type{filter};
#endif
    }

} // namespace cf
