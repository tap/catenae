// Copyright 2026 Timothy Place
//
// A residual suppressor at q31 is a type whose contract holds; its reset, the first of its
// arithmetic, does not compile.
// @relation(CAT-RESIDUAL-SUPPRESSOR-012, scope=line)
// Expect: a residual suppressor's arithmetic is float or double

#include "catenae/residual_suppressor.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using format = float;
#else
    using format = catenae::q31;
#endif
    using stage = catenae::residual_suppressor<format, 1, 1, 64>;

    static_assert(catenae::is_stage<stage>::value, "the contract holds");

    inline void reset(const stage& s, stage::state& st) {
        s.reset(st);
    }

} // namespace cf
