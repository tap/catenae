// Copyright 2026 Timothy Place
//
// A crossover of four bands joined to a band sum of three: the chain refuses the joint in its own
// words, the two ports of unlike widths.
// @relation(CAT-BAND-SUM-005, scope=line)
// Expect: catenae: one stage's output and the next stage's input have different channel counts

#include <cstddef>
#include <utility>

#include "catenae/band_sum.h"
#include "catenae/crossover.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_bands = 4;
#else
    constexpr std::size_t k_bands = 3;
#endif
    using split = catenae::crossover<float, 2, 4>;
    using joint = decltype(std::declval<const split&>() | catenae::band_sum<float, 2, k_bands>{});

} // namespace cf


static_assert(cf::joint::input_group == 1, "the chain's type is formed");
