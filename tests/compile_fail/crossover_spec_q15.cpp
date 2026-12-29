// Copyright 2026 Timothy Place
//
// A crossover's spec in q15: its frequencies would be words of a format the designer has not.
// @relation(CAT-CROSSOVER-DESIGN-016, scope=line)
// Expect: catenae: a crossover is float's or double's: in a fixed-point chain, convert to float or double before it and
// back after its bands Never: catenae: a crossover's samples are float or double

#include "catenae/crossover_design.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using sample = float;
#else
    using sample = catenae::q15;
#endif
    static_assert(sizeof(catenae::crossover_spec<sample, 4>) > 0, "the type is formed");

} // namespace cf
