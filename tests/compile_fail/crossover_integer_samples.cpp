// Copyright 2026 Timothy Place
//
// A crossover of raw integers, which are no sample format: its message is not a fixed-point one's,
// since there is nothing to convert.
// @relation(CAT-CROSSOVER-DESIGN-016, scope=line)
// Expect: catenae: a crossover's samples are float or double
// Never: in a fixed-point chain

#include <cstdint>

#include "catenae/crossover.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using sample = double;
#else
    using sample = std::int32_t;
#endif
    static_assert(sizeof(catenae::crossover<sample, 2, 4>) > 0, "the type is formed");

} // namespace cf
