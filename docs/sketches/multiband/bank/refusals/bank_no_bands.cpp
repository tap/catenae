// Copyright 2026 Timothy Place

// A filter bank of no band.
// Expect: a filter bank has a band or more

#include "sketch/filter_bank.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_bands = 1;
#else
    constexpr std::size_t k_bands = 0;
#endif

    static_assert(sizeof(sketch::filter_bank<float, 2, k_bands>) > 0, "the type is formed");

} // namespace cf
