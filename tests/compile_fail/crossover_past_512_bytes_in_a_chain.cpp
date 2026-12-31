// Copyright 2026 Timothy Place
//
// Sixteen bands of order 11 in float are past 512 bytes, and a chain of them prints the crossover's own
// message alone, not the traits' after it.
// @relation(CAT-CROSSOVER-032, scope=line)
// Expect: catenae: a crossover's design is at most 512 bytes: fewer bands, a lower order, or float
// Never: a stage's configuration is at most|constant expression|no matching

#include <cstddef>

#include "catenae/band_sum.h"
#include "catenae/crossover.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_order = 12;
#else
    constexpr std::size_t k_order = 11;
#endif
    using split = catenae::crossover<float, 2, 16, k_order>;

    inline auto join(const split& bands) {
        return bands | catenae::band_sum<float, 2, 16>{};
    }

} // namespace cf
