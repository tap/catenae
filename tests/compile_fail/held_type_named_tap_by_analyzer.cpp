// Copyright 2026 Timothy Place
//
// A stage asked for by an analyzer's type whose tap has a name: a name hides what its stage
// holds, and nothing else in the chain holds one. The name compiles.
// @relation(CAT-NAMED-002, CAT-TAP-005, CAT-CHAIN-016, scope=line)
// Expect: catenae: stage<T>\(\): this chain has no stage of type T, none named T, and no emit.*that holds a T

#include "catenae/gain.h"
#include "catenae/named.h"
#include "catenae/peak_meter.h"
#include "catenae/tap.h"

namespace cf {

    using meter_t = catenae::peak_meter<float, 1, 48>;
    struct level;
    constexpr auto k_chain = catenae::gain<float, 1>{0.5f, 0} | catenae::name<level>(catenae::tap{meter_t{}});
#ifdef CATENAE_CF_CONTROL
    constexpr auto k_stage = k_chain.stage<level>();
#else
    constexpr auto k_stage = k_chain.stage<meter_t>();
#endif

} // namespace cf


static_assert(sizeof(cf::k_stage) != 0, "the tap");
