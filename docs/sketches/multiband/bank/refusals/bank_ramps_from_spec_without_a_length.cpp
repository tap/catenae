// Copyright 2026 Timothy Place

// The ramping form made from a spec with no length: a length of 0 is a jump, and is written.
// Expect: a filter bank that ramps takes its ramp.s length: write from_spec\(spec, ramp_frames\)

#include "sketch/filter_bank.h"

namespace cf {

    using moving_t = sketch::filter_bank<float, 1, 10, 1, sketch::redesign::ramps>;

    inline bool made() {
#ifdef CATENAE_CF_CONTROL
        return moving_t::from_spec(sketch::filter_bank_spec<float, 10>{}, 0).has_value();
#else
        return moving_t::from_spec(sketch::filter_bank_spec<float, 10>{}).has_value();
#endif
    }

} // namespace cf
