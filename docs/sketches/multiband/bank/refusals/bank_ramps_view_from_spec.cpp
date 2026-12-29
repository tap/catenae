// Copyright 2026 Timothy Place

// A ramping form's design past 512 bytes made with no table for it to view.
// Expect: a ramping filter bank's design this large is a view of a table its caller keeps

#include "sketch/filter_bank.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_sections = 1;
#else
    constexpr std::size_t k_sections = 3;
#endif

    inline bool made() {
        using bank_t = sketch::filter_bank<float, 1, 10, k_sections, sketch::redesign::ramps>;
        return bank_t::from_spec(sketch::filter_bank_spec<float, 10>{}, 480).has_value();
    }

} // namespace cf
