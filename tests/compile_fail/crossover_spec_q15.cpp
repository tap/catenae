// Copyright 2026 Timothy Place
//
// A crossover's spec in q15: its frequencies would be for a designer the format has not.
// @relation(CAT-CROSSOVER-DESIGN-016, scope=line)
// Expect: catenae: a crossover in fixed point is Q4.27's: in a chain of q15 or q31, convert to q4_27 before it and back
// Never: catenae: a crossover's samples are float or double

#include "catenae/crossover_design.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using sample = catenae::q4_27;
#else
    using sample = catenae::q15;
#endif
    static_assert(sizeof(catenae::crossover_spec<sample, 4>) > 0, "the type is formed");

} // namespace cf
