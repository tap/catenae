// Copyright 2026 Timothy Place

// The ramping form given the static form's design between calls: the length would be nobody's.
// Expect: a filter bank that ramps takes its ramp.s length: write \{filter, ramp_frames\}; 0 jumps

#include "sketch/filter_bank.h"

namespace cf {

    using moving_t = sketch::filter_bank<float, 1, 10, 1, sketch::redesign::ramps>;

    inline void set(moving_t& stage, const moving_t::filter_type& filter) {
#ifdef CATENAE_CF_CONTROL
        stage.set_design(stage.design().with_filter(filter));
#else
        stage.set_design(filter);
#endif
    }

} // namespace cf
