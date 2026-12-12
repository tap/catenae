// Copyright 2026 Timothy Place
//
// A howl guard whose detector's type decides at a hop other than its canceller's.
// @relation(CAT-HOWL-GUARD-001, scope=line)
// Expect: a guard's detector decides at its canceller's hop

#include <cstddef>

#include "catenae/canceller.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_hop = 64;
#else
    constexpr std::size_t k_hop = 32;
#endif

    using guard_t     = catenae::howl_guard<float, 1>;
    using canceller_t = catenae::canceller<float, 1, 1, k_hop, 2, catenae::kalman, catenae::no_prewhitening, guard_t>;

    static_assert(sizeof(canceller_t::state) > 0, "the state is formed");

} // namespace cf
