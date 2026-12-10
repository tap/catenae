// Copyright 2026 Timothy Place
//
// A canceller whose shadow has more partitions than its filter.
// @relation(CAT-CANCELLER-017, scope=line)
// Expect: a canceller's shadow has at most its partitions

#include "catenae/canceller.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_shadow = 2;
#else
    constexpr std::size_t k_shadow = 3;
#endif

    static_assert(sizeof(catenae::canceller<float, 1, 1, 64, 2, catenae::kalman, catenae::no_prewhitening,
                                            catenae::no_guard, k_shadow>)
                      > 0,
                  "the type is formed");

} // namespace cf
