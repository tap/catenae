// Copyright 2026 Timothy Place
//
// A crossover's design in q31, as a table's author would name it.
// @relation(CAT-CROSSOVER-DESIGN-016, scope=line)
// Expect: catenae: a crossover is float's or double's: in a fixed-point chain, convert to float or double before it and
// back after its bands Never: catenae: a crossover's samples are float or double

#include "catenae/crossover_design.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using sample = double;
#else
    using sample = catenae::q31;
#endif
    static_assert(sizeof(catenae::crossover_design<sample, 4>) > 0, "the type is formed");

} // namespace cf
