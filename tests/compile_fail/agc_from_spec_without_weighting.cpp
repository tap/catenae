// Copyright 2026 Timothy Place
//
// from_spec(spec) on an agc that has a weighting: each form is made with its own arguments.
// @relation(CAT-AGC-030, scope=line)
// Expect: an agc with a weighting is made with it

#include "catenae/agc.h"
#include "catenae/biquad.h"

namespace cf {

    using weighted = catenae::agc<float, 1, catenae::biquad<float, 1>>;

    inline bool made(const catenae::biquad<float, 1>& weighting) {
#ifdef CATENAE_CF_CONTROL
        return weighted::from_spec(catenae::agc_spec{}, weighting).has_value();
#else
        static_cast<void>(weighting);
        return weighted::from_spec(catenae::agc_spec{}).has_value();
#endif
    }

} // namespace cf
