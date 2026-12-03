// Copyright 2026 Timothy Place and the catenae contributors
// A stage asked for by a type the chain has two of: those are named by position.
// Verifies CAT-CHAIN-016.
// Expect: catenae: stage<T>\(\): this chain has more than one stage of type T
#include "catenae/delay.h"
#include "catenae/gain.h"

namespace cf {
#ifdef CATENAE_CF_CONTROL
    constexpr auto k_chain = catenae::gain<float, 1>{1.0f, 0} | catenae::delay<float, 1, 4>{};
#else
    constexpr auto k_chain =
        catenae::gain<float, 1>{1.0f, 0} | catenae::delay<float, 1, 4>{} | catenae::gain<float, 1>{0.5f, 0};
#endif
    constexpr catenae::gain<float, 1> k_stage = k_chain.stage<catenae::gain<float, 1>>();
} // namespace cf

static_assert(cf::k_stage.ramp_frames() == 0, "the gain");
