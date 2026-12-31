// Copyright 2026 Timothy Place
//
// A crossover of order 0, which is no filter.
// @relation(CAT-CROSSOVER-DESIGN-016, scope=line)
// Expect: catenae: a crossover's order is 1 to 16
// Never: a crossover in Q4|no matching function

#include <cstddef>

#include "catenae/crossover.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_order = 4;
#else
    constexpr std::size_t k_order = 0;
#endif
    using moving = catenae::crossover<float, 2, 4, k_order>;

    inline auto make(const moving::spec_type& spec) {
        return moving::from_spec(spec, 480);
    }

} // namespace cf
