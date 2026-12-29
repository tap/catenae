// Copyright 2026 Timothy Place
//
// A band sum of raw integers, which are no sample format: its message is not a fixed-point one's, since
// there is nothing to convert.
// @relation(CAT-BAND-SUM-005, scope=line)
// Expect: catenae: a band sum's samples are float or double
// Never: in a fixed-point chain

#include <cstdint>

#include "catenae/band_sum.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using sample = double;
#else
    using sample = std::int32_t;
#endif
    static_assert(sizeof(catenae::band_sum<sample, 2, 4>) > 0, "the type is formed");

} // namespace cf
