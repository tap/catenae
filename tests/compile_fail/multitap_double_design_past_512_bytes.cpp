// Copyright 2026 Timothy Place
//
// A multitap of 31 taps in double, whose design would pass 512 bytes.
// @relation(CAT-MULTITAP-002, scope=line)
// Expect: a multitap's design holds at most 62 taps in float, 30 in double and 61 in fixed point

#include "catenae/multitap.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_taps = 30;
#else
    constexpr std::size_t k_taps = 31;
#endif

    static_assert(sizeof(catenae::multitap<double, 1, k_taps>) > 0, "the type is formed");

} // namespace cf
