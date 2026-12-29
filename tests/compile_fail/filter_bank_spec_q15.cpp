// Copyright 2026 Timothy Place
//
// A spec whose bands are q15: a filter bank runs in float or double between two converts.
// @relation(CAT-FILTER-BANK-DESIGN-022, scope=line)
// Expect: catenae: a filter bank is float's or double's: in a fixed-point chain, convert to float or double
// Never: catenae: a filter bank's samples are float or double

#include "catenae/filter_bank_design.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using sample = float;
#else
    using sample = catenae::q15;
#endif
    static_assert(sizeof(catenae::filter_bank_spec<sample, 10>) > 0, "the type is formed");

} // namespace cf
