// Copyright 2026 Timothy Place
//
// A multiband of a crossover in q31: the crossover's refusal says what to do, and the multiband adds
// nothing to it.
// @relation(CAT-CROSSOVER-DESIGN-016, CAT-MULTIBAND-004, scope=line)
// Expect: catenae: a crossover in fixed point is Q4.27's: in a chain of q15 or q31, convert to q4_27 before it and back
// Never: catenae: a multiband

#include "catenae/gain.h"
#include "catenae/multiband.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using sample = catenae::q4_27;
#else
    using sample = catenae::q31;
#endif
    using level = catenae::gain<sample, 2>;
    static_assert(sizeof(catenae::multiband<catenae::crossover<sample, 2, 2>, level, level>) > 0, "the type is formed");

} // namespace cf
