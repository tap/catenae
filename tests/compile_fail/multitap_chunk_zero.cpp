// Copyright 2026 Timothy Place
//
// A multitap whose chunk is no frame.
// @relation(CAT-MULTITAP-003, scope=line)
// Expect: a multitap's chunk is 1 to 65536 frames

#include "catenae/multitap.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_chunk = 1;
#else
    constexpr std::size_t k_chunk = 0;
#endif

    static_assert(sizeof(catenae::multitap<float, 1, 4, catenae::delay_read::hermite, k_chunk>) > 0,
                  "the type is formed");

} // namespace cf
