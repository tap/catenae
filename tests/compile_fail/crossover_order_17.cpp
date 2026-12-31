// Copyright 2026 Timothy Place
//
// A crossover's design at order 17, past the highest there is.
// @relation(CAT-CROSSOVER-DESIGN-016, scope=line)
// Expect: catenae: a crossover's order is 1 to 16
// Never: a crossover in Q4|no matching function

#include <cstddef>

#include "catenae/crossover_design.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_order = 8;
#else
    constexpr std::size_t k_order = 17;
#endif
    using design = catenae::crossover_design<float, 4, k_order>;

    inline auto make(const design::spec_type& spec) {
        return design::from_spec(spec);
    }

} // namespace cf
