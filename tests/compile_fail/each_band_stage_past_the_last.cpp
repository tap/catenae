// Copyright 2026 Timothy Place
//
// A band asked for by a position past the last.
// @relation(CAT-EACH-BAND-009, scope=line)
// Expect: catenae: stage<I>\(\): this each_band<> has fewer bands

#include <cstddef>

#include "catenae/delay.h"
#include "catenae/each_band.h"
#include "catenae/gain.h"

namespace cf {

    using trim = catenae::gain<float, 1>;
    using line = catenae::delay<float, 1, 3>;
    using held = catenae::each_band<trim, line, catenae::delay<float, 1, 5>>;

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_asked = 2;
#else
    constexpr std::size_t k_asked = 3;
#endif
    constexpr held k_held{trim{1.0f, 0}, line{}, catenae::delay<float, 1, 5>{}};
    constexpr auto k_stage = k_held.stage<k_asked>();

} // namespace cf


static_assert(sizeof(cf::k_stage) != 0, "a delay");
