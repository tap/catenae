// Copyright 2026 Timothy Place

// The static form given a design that ramps between calls.
// Expect: the static form takes no ramp: a filter bank that ramps is redesign::ramps

#include "sketch/filter_bank.h"

namespace cf {

    using still_t  = sketch::filter_bank<float, 1, 10>;
    using ramped_t = sketch::ramped_filter_bank_design<float, 10>;

    inline void set(still_t& stage, const ramped_t& design) {
#ifdef CATENAE_CF_CONTROL
        stage.set_design(design.filter);
#else
        stage.set_design(design);
#endif
    }

} // namespace cf
