// Copyright 2026 Timothy Place
//
// A crossover in Q4.27, a strip's format: it is run in float or double between two converts.
// @relation(CAT-CROSSOVER-DESIGN-016, scope=line)
// Expect: catenae: a crossover is float's or double's: in a fixed-point chain, convert to float or double before it and
// back after its bands Never: catenae: a crossover's samples are float or double

#include "catenae/crossover.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using sample = float;
#else
    using sample = catenae::q4_27;
#endif
    static_assert(sizeof(catenae::crossover<sample, 2, 4>) > 0, "the type is formed");

} // namespace cf
