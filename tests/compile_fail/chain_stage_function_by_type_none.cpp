// Copyright 2026 Timothy Place
//
// A stage asked for through the namespace's function by a type the chain has none of: the
// member's message.
// @relation(CAT-CHAIN-020, scope=line)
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
    constexpr asked k_stage = catenae::stage<asked>(k_chain);

} // namespace cf


static_assert(sizeof(cf::k_stage) != 0, "a delay");
