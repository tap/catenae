// Copyright 2026 Timothy Place
//
// The moving form's design in Q4.27 at order 7, an odd one: the message says which orders that format has,
// and prints once.
// @relation(CAT-CROSSOVER-DESIGN-016, scope=line)
// Expect: catenae: a crossover in Q4\.27 is of order 4, 8, 12 or 16, 24 to 96 dB an octave: the other orders are
// Never: order is 1 to 16|no matching function

#include <cstddef>

#include "catenae/crossover_design.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_order = 8;
#else
    constexpr std::size_t k_order = 7;
#endif
    using design = catenae::ramped_crossover_design<catenae::q4_27, 4, k_order>;

    inline auto make(const design::spec_type& spec) {
        return design::from_spec(spec, 480);
    }

} // namespace cf
