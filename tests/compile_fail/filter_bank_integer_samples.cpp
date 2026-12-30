// Copyright 2026 Timothy Place
//
// A filter bank of integers, which are no format.
// @relation(CAT-FILTER-BANK-DESIGN-022, scope=line)
// Expect: catenae: a filter bank's samples are float or double

#include "catenae/filter_bank.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using sample = float;
#else
    using sample = int;
#endif
    static_assert(sizeof(catenae::filter_bank<sample, 2, 10>) > 0, "the type is formed");

} // namespace cf
