// Copyright 2026 Timothy Place
//
// A multitap of 62 taps in q31, whose design would pass 512 bytes: a fixed-point glide's word is 12
// bytes, so it holds 61, one fewer than float's 62.
// @relation(CAT-MULTITAP-002, CAT-MULTITAP-019, scope=line)
// Expect: a multitap's design holds at most 62 taps in float, 30 in double and 61 in fixed point

#include "catenae/multitap.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_taps = 61;
#else
    constexpr std::size_t k_taps = 62;
#endif

    static_assert(sizeof(catenae::multitap<catenae::q31, 1, k_taps>) > 0, "the type is formed");

} // namespace cf
