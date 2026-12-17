// Copyright 2026 Timothy Place
//
// A stage asked for by a generator's type that an emit and an overlay with no name both hold:
// those are reached by position, or by a name each.
// @relation(CAT-CHAIN-016, CAT-EMIT-005, CAT-OVERLAY-005, scope=line)
// Expect: catenae: stage<T>\(\): this chain has more than one stage of type T, named T or holding a T: reach it by

#include "catenae/emit.h"
#include "catenae/gain.h"
#include "catenae/overlay.h"
#include "catenae/tone.h"

namespace cf {

    using tone_t = catenae::tone<float, 1>;
#ifdef CATENAE_CF_CONTROL
    constexpr auto k_chain = catenae::emit{tone_t{0.01, 0.5f}} | catenae::gain<float, 1>{1.0f, 0};
#else
    constexpr auto k_chain = catenae::emit{tone_t{0.01, 0.5f}} | catenae::overlay{tone_t{0.02, 0.5f}};
#endif
    constexpr catenae::emit<1, tone_t> k_stage = k_chain.stage<tone_t>();

} // namespace cf


static_assert(sizeof(cf::k_stage) != 0, "the emit");
