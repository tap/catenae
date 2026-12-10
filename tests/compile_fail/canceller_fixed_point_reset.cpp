// Copyright 2026 Timothy Place
//
// A canceller at q31 is a type whose contract holds; its reset, the first of its arithmetic, does
// not compile.
// @relation(CAT-CANCELLER-018, scope=line)
// Expect: a canceller's arithmetic is float or double

#include "catenae/canceller.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using format = float;
#else
    using format = catenae::q31;
#endif
    using stage = catenae::canceller<format, 1, 1, 64, 2>;

    inline void reset(const stage& c, stage::state& st) {
        c.reset(st);
    }

} // namespace cf
