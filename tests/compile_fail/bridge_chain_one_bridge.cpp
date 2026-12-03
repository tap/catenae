// Copyright 2026 Timothy Place and the catenae contributors
// A chain through bridge with no bridge in it: that is rational's chain, by another name.
// Verifies CAT-BRIDGE-CHAIN-001.
// Expect: a chain through bridge has exactly one bridge stage
#include "catenae/bridge_chain.h"

namespace cf {
#ifdef CATENAE_CF_CONTROL
    using chain = catenae::bridge_chain<float, 1, catenae::economy, catenae::ratio_t<160, 147>, catenae::ratio_t<2, 1>>;
#else
    using chain = catenae::bridge_chain<float, 1, catenae::economy, catenae::ratio_t<3, 1>, catenae::ratio_t<2, 1>>;
#endif
    static_assert(catenae::is_chain<chain>::value, "a chain");
} // namespace cf
