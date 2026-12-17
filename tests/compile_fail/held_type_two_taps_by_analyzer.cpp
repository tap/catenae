// Copyright 2026 Timothy Place
//
// A stage asked for by an analyzer's type that two taps with no name hold: those are reached by
// position, or by a name each.
// @relation(CAT-CHAIN-016, CAT-TAP-005, scope=line)
// Expect: catenae: stage<T>\(\): this chain has more than one stage of type T, named T or holding a T: reach it by

#include "catenae/gain.h"
#include "catenae/peak_meter.h"
#include "catenae/tap.h"

namespace cf {

    using meter_t = catenae::peak_meter<float, 1, 48>;
#ifdef CATENAE_CF_CONTROL
    constexpr auto k_chain = catenae::tap{meter_t{}} | catenae::gain<float, 1>{0.5f, 0};
#else
    constexpr auto k_chain = catenae::tap{meter_t{}} | catenae::gain<float, 1>{0.5f, 0} | catenae::tap{meter_t{}};
#endif
    constexpr catenae::tap<1, meter_t> k_stage = k_chain.stage<meter_t>();

} // namespace cf


static_assert(sizeof(cf::k_stage) != 0, "the tap");
