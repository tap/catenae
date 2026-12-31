// Copyright 2026 Timothy Place
//
// A crossover in Q4.27 at order 10, whose Butterworth has a real pole: the message says which orders
// that format has, and prints once.
// @relation(CAT-CROSSOVER-DESIGN-016, scope=line)
// Expect: catenae: a crossover in Q4\.27 is of order 4, 8, 12 or 16, 24 to 96 dB an octave: the other orders are
// Never: order is 1 to 16|no matching function

#include <cstddef>

#include "catenae/crossover.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_order = 12;
#else
    constexpr std::size_t k_order = 10;
#endif
    using fixed = catenae::crossover<catenae::q4_27, 2, 4, k_order, catenae::redesign::steps>;

    inline auto make(const fixed::spec_type& spec) {
        return fixed::from_spec(spec);
    }

} // namespace cf
