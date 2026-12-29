// Copyright 2026 Timothy Place
//
// A design given through the namespace's function to a band of a type the holder has none of: the
// holder's message.
// @relation(CAT-EACH-BAND-009, scope=line)
// Expect: catenae: stage<T>\(\): this each_band<> has no band of type T, none named T, and no emit.*that holds a T

#include "catenae/delay.h"
#include "catenae/each_band.h"
#include "catenae/gain.h"

namespace cf {

    using trim = catenae::gain<float, 1>;
    using line = catenae::delay<float, 1, 3>;
    using held = catenae::each_band<trim, line, catenae::delay<float, 1, 5>>;

#ifdef CATENAE_CF_CONTROL
    using asked = trim;
#else
    using asked = catenae::gain<float, 2>;
#endif

    inline void quieter(held& bands) {
        catenae::apply_design<asked>(bands, trim::design_type{0.5f, 0});
    }

} // namespace cf
