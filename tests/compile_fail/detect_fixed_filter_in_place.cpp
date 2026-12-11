// Copyright 2026 Timothy Place
//
// A q31 compressor whose detector's filter does not run in place: the copy is made first and the
// filter runs over it. The control is the same filter in Q4.27, whose input is its own.
// @relation(CAT-DETECT-004, scope=line)
// Expect: in q15 and q31 a detector's filter runs in place

#include "catenae/compressor.h"
#include "catenae/mix.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using sample = catenae::q4_27;
#else
    using sample = catenae::q31;
#endif

    static_assert(sizeof(catenae::compressor<sample, 2, catenae::detect::input<catenae::mix<catenae::q4_27, 2, 2>>>)
                      > 0,
                  "the type is formed");

} // namespace cf
