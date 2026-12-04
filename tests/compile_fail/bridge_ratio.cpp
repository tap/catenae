// Copyright 2026 Timothy Place
//
// bridge at a ratio of rational's: bridge converts 44.1 <-> 48 kHz and nothing else (D12).
// @relation(CAT-BRIDGE-004, scope=line)
// Expect: a bridge's ratio is ratio_t<160, 147>

#include "catenae/bridge.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using stage = catenae::bridge<float, 1, catenae::ratio_t<160, 147>>;
#else
    using stage = catenae::bridge<float, 1, catenae::ratio_t<2, 1>>;
#endif
    static_assert(catenae::stage_traits<stage>::opted_in, "a stage");

} // namespace cf
