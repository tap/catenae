// Copyright 2026 Timothy Place
//
// A parallel past 512 bytes is a stage, and an arm of it past them is not: an arm of 516 beside an empty one.
// @relation(CAT-STAGE-007, scope=line)
// Expect: catenae: a stage's configuration is at most 512 bytes

#include "catenae/delay.h"
#include "catenae/parallel.h"

namespace cf {

    using dry = catenae::delay<float, 1, 4>;

    /// A delay that holds a table by value.
    struct arm : dry {
#ifdef CATENAE_CF_CONTROL
        float table[128]; // 512 bytes, and the pair more
#else
        float table[129];
#endif
    };

} // namespace cf


namespace catenae {

    template <>
    struct is_stage<cf::arm> : std::true_type {};

} // namespace catenae


using pair = catenae::parallel<cf::arm, cf::dry>;
static_assert(catenae::stage_traits<pair>::input_group == 1 && sizeof(pair) > 512, "the pair is a stage");
