// Copyright 2026 Timothy Place

// The static form made of a design that ramps.
// Expect: the static form takes no ramp: a filter bank that ramps is redesign::ramps

#include "sketch/filter_bank.h"

namespace cf {

    using still_t  = sketch::filter_bank<float, 1, 10>;
    using ramped_t = sketch::ramped_filter_bank_design<float, 10>;

    constexpr still_t stage_of(const ramped_t& design) {
#ifdef CATENAE_CF_CONTROL
        return still_t(design.filter);
#else
        return still_t(design);
#endif
    }

} // namespace cf
