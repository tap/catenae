// Copyright 2026 Timothy Place and the catenae contributors
// Five half-bands down: the first stage's lower rate is 16 times the chain's lowest, a design
// divisor no profile pins (1, 2, 3, 4, 6, 8 and 12), so the chain does not exist. Four are 8 at most.
// Verifies CAT-RATIONAL-CHAIN-001.
// Expect: the profile pins no design at this band and design divisor
#include "catenae/rational_chain.h"

namespace cf {
    using half = catenae::ratio_t<1, 2>;
#ifdef CATENAE_CF_CONTROL
    using chain = catenae::rational_chain<float, 2, catenae::economy, half, half, half, half>;
#else
    using chain = catenae::rational_chain<float, 2, catenae::economy, half, half, half, half, half>;
#endif
    static_assert(catenae::stage_traits<chain>::opted_in, "a stage");
} // namespace cf
