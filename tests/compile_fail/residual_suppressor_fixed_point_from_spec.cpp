// Copyright 2026 Timothy Place
//
// from_spec() at q31: a fixed-point residual suppressor is not designed.
// @relation(CAT-RESIDUAL-SUPPRESSOR-012, scope=line)
// Expect: a fixed-point residual suppressor is not designed

#include "catenae/residual_suppressor_design.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using format = float;
#else
    using format = catenae::q31;
#endif
    using design = catenae::residual_suppressor_design<format, 64>;

    inline bool made(const design::spec_type& s) {
        return design::from_spec(s).has_value();
    }

} // namespace cf
