// Copyright 2026 Timothy Place
//
// A stage asked for by a type the chain has none of.
// @relation(CAT-CHAIN-016, scope=line)
// Expect: catenae: stage<T>\(\): this chain has no stage of type T, none named T, and no emit.*that holds a T

#include "catenae/delay.h"
#include "catenae/gain.h"

namespace cf {

    constexpr auto k_chain = catenae::gain<float, 1>{1.0f, 0} | catenae::delay<float, 1, 4>{};
#ifdef CATENAE_CF_CONTROL
    using asked = catenae::delay<float, 1, 4>;
#else
    using asked = catenae::delay<float, 1, 8>;
#endif
    constexpr asked k_stage = k_chain.stage<asked>();

} // namespace cf


static_assert(sizeof(cf::k_stage) != 0, "a delay");
