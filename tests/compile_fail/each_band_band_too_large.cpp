// Copyright 2026 Timothy Place
//
// A holder past 512 bytes is a stage, and a band of it past them is not: a band of 516 bytes beside one of 512.
// @relation(CAT-EACH-BAND-010, CAT-STAGE-007, scope=line)
// Expect: catenae: a stage's configuration is at most 512 bytes

#include <cstddef>
#include <type_traits>

#include "catenae/delay.h"
#include "catenae/each_band.h"

namespace cf {

    /// A delay that holds a table by value.
    template <std::size_t Values>
    struct table : catenae::delay<float, 1, 4> {
        float values[Values];
    };

#ifdef CATENAE_CF_CONTROL
    using band = table<128>; // 512 bytes, and the pair more
#else
    using band = table<129>;
#endif

} // namespace cf


namespace catenae {

    template <std::size_t Values>
    struct is_stage<cf::table<Values>> : std::true_type {};

} // namespace catenae


using held = catenae::each_band<cf::band, cf::table<128>>;
static_assert(catenae::stage_traits<held>::input_group == 1 && sizeof(held) > 512, "the holder is a stage");
