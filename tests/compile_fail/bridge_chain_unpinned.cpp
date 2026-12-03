// Copyright 2026 Timothy Place and the catenae contributors
// A chain that dips below its lower end by more than bridge's step: 48 to 44.1 to 22.05 to 88.2
// kHz runs its up4 at 147/320 of the 48 kHz end, a divisor no profile pins.
// Verifies CAT-BRIDGE-CHAIN-001.
// Expect: by a fraction other than 147/160, which no profile pins
#include "catenae/bridge_chain.h"

namespace cf {
#ifdef CATENAE_CF_CONTROL
    using chain = catenae::bridge_chain<float, 1, catenae::economy, catenae::ratio_t<147, 160>, catenae::ratio_t<2, 1>>;
#else
    using chain = catenae::bridge_chain<float, 1, catenae::economy, catenae::ratio_t<147, 160>, catenae::ratio_t<1, 2>,
                                        catenae::ratio_t<4, 1>>;
#endif
    static_assert(catenae::is_chain<chain>::value, "a chain");
} // namespace cf
