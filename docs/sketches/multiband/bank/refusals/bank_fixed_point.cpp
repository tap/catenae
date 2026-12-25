// Copyright 2026 Timothy Place

// A filter bank in fixed point: it is float's and double's alone.
// Expect: a filter bank is float's or double's

#include "catenae/sample_format.h"
#include "sketch/filter_bank.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using sample_t = double;
#else
    using sample_t = catenae::q31;
#endif

    static_assert(sizeof(sketch::filter_bank_table<sample_t, 10, 1>) > 0, "the type is formed");

} // namespace cf
