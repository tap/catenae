// Copyright 2026 Timothy Place
//
// from_spec(spec, filter) on a compressor that has none: each form is made with its own arguments.
// @relation(CAT-DETECT-005, scope=line)
// Expect: a dynamics stage with a filter is made with it

#include "catenae/biquad.h"
#include "catenae/compressor.h"

namespace cf {

    inline bool made(const catenae::biquad<float, 1>& filter) {
#ifdef CATENAE_CF_CONTROL
        static_cast<void>(filter);
        return catenae::compressor<float, 1>::from_spec(catenae::compressor_spec{}).has_value();
#else
        return catenae::compressor<float, 1>::from_spec(catenae::compressor_spec{}, filter).has_value();
#endif
    }

} // namespace cf
