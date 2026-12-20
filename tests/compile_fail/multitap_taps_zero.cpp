// Copyright 2026 Timothy Place
//
// A multitap of no tap.
// @relation(CAT-MULTITAP-003, scope=line)
// Expect: a multitap has at least one tap

#include "catenae/multitap.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_taps = 1;
#else
    constexpr std::size_t k_taps = 0;
#endif

    static_assert(sizeof(catenae::multitap<float, 2, k_taps>) > 0, "the type is formed");

} // namespace cf
