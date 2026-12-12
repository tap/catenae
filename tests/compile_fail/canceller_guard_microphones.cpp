// Copyright 2026 Timothy Place
//
// A canceller whose howl guard guards fewer microphones than it has.
// @relation(CAT-CANCELLER-046, scope=line)
// Expect: a canceller's howl guard guards each of its microphones

#include <cstddef>

#include "catenae/canceller.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_guarded = 2;
#else
    constexpr std::size_t k_guarded = 1;
#endif

    using guard_t = catenae::howl_guard<float, k_guarded>;

    static_assert(sizeof(catenae::canceller<float, 1, 2, 64, 2, catenae::kalman, catenae::no_prewhitening, guard_t>)
                      > 0,
                  "the type is formed");

} // namespace cf
