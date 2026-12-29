// Copyright 2026 Timothy Place
//
// A band named by the const type that `decltype` gives a constant: what holds a stage holds its own type,
// and each_band{a, b} deduces it.
// @relation(CAT-EACH-BAND-003, CAT-CHAIN-017, scope=line)
// Expect: catenae: a stage that another holds is named by its own type

#include <type_traits>

#include "catenae/delay.h"
#include "catenae/each_band.h"
#include "catenae/gain.h"

namespace cf {

    constexpr catenae::gain<float, 1> k_half{0.5f, 0};
#ifdef CATENAE_CF_CONTROL
    using band = std::remove_const_t<decltype(k_half)>;
#else
    using band = decltype(k_half);
#endif
    using held = catenae::each_band<band, catenae::delay<float, 1, 3>>;

} // namespace cf


static_assert(sizeof(cf::held) != 0, "a holder of two bands");
