// Copyright 2026 Timothy Place

// The ramping form's design taken from a table with no length.
// Expect: a filter bank that ramps takes its ramp.s length: write from_table\(table, numbers, ramp_frames\); 0 jumps

#include "sketch/filter_bank.h"

namespace cf {

    using moving_t = sketch::filter_bank<float, 1, 10, 1, sketch::redesign::ramps>;
    using table_t  = moving_t::design_type::table_type;

    constexpr moving_t::design_type taken(const table_t& table) {
#ifdef CATENAE_CF_CONTROL
        return moving_t::design_type::from_table(table.sections, table.numbers, 0);
#else
        return moving_t::design_type::from_table(table.sections, table.numbers);
#endif
    }

} // namespace cf
