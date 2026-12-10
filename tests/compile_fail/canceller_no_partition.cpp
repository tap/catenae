// Copyright 2026 Timothy Place
//
// A canceller whose filter has no partition.
// @relation(CAT-CANCELLER-017, scope=line)
// Expect: a canceller's filter has a partition at least

#include "catenae/canceller.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_partitions = 1;
#else
    constexpr std::size_t k_partitions = 0;
#endif

    static_assert(sizeof(catenae::canceller<float, 1, 1, 64, k_partitions, catenae::kalman, catenae::no_prewhitening,
                                            catenae::no_guard, 0>)
                      > 0,
                  "the type is formed");

} // namespace cf
