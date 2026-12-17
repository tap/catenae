// Copyright 2026 Timothy Place
//
// Two stages of a chain with one name: a name is asked for one stage.
// @relation(CAT-NAMED-002, scope=line)
// Expect: catenae: stage<T>\(\): this chain has more than one stage of type T, named T or holding a T: reach it by

#include "catenae/chain.h"
#include "catenae/gain.h"
#include "catenae/named.h"

namespace cf {

    using trim_t = catenae::named<struct trim_name, catenae::gain<float, 1>>;
#ifdef CATENAE_CF_CONTROL
    using fader_t = catenae::named<struct fader_name, catenae::gain<float, 1>>;
#else
    using fader_t = catenae::named<struct trim_name, catenae::gain<float, 1>>;
#endif
    constexpr auto                    k_chain = catenae::chain(trim_t{1.0f, 0}) | fader_t{0.5f, 0};
    constexpr catenae::gain<float, 1> k_stage = k_chain.stage<trim_name>();

} // namespace cf


static_assert(cf::k_stage.ramp_frames() == 0, "the trim");
