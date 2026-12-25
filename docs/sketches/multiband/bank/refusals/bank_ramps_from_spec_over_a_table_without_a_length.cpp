// Copyright 2026 Timothy Place

// The ramping form made from a spec over a table with no length.
// Expect: a filter bank that ramps takes its ramp.s length: write from_spec\(spec, table, ramp_frames\); 0 jumps

#include "sketch/filter_bank.h"

namespace cf {

    using moving_t = sketch::filter_bank<float, 1, 31, 3, sketch::redesign::ramps>;

    inline bool made() {
        static std::array<sketch::band_section<float>, 31 * 3> table{};
#ifdef CATENAE_CF_CONTROL
        return moving_t::from_spec(sketch::filter_bank_spec<float, 31>{}, table, 0).has_value();
#else
        return moving_t::from_spec(sketch::filter_bank_spec<float, 31>{}, table).has_value();
#endif
    }

} // namespace cf
