// Copyright 2026 Timothy Place

// A filter bank asked to ramp to a new design: the static form alone is written.
// Expect: a filter bank that ramps to a new design is not yet written

#include "sketch/filter_bank.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr sketch::redesign k_redesign = sketch::redesign::steps;
#else
    constexpr sketch::redesign k_redesign = sketch::redesign::ramps;
#endif

    static_assert(sizeof(sketch::filter_bank<float, 2, 10, 1, k_redesign>) > 0, "the type is formed");

} // namespace cf
