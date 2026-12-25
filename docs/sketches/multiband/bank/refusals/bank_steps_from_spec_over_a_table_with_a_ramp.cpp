// Copyright 2026 Timothy Place

// The static form made from a spec over a table and a ramp's length.
// Expect: the static form takes no ramp: a filter bank that ramps is redesign::ramps

#include "sketch/filter_bank.h"

namespace cf {

    using still_t = sketch::filter_bank<float, 1, 31, 3>;

    inline bool made() {
        static std::array<sketch::band_section<float>, 31 * 3> table{};
#ifdef CATENAE_CF_CONTROL
        return still_t::from_spec(sketch::filter_bank_spec<float, 31>{}, table).has_value();
#else
        return still_t::from_spec(sketch::filter_bank_spec<float, 31>{}, table, 480).has_value();
#endif
    }

} // namespace cf
