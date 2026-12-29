// Copyright 2026 Timothy Place

// A bank of 10 bands over 2 channels joined to a stage of 2 channels: its output is 20.
// Expect: one stage's output and the next stage's input have different channel counts

#include "catenae/chain.h"
#include "catenae/gain.h"
#include "sketch/filter_bank.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_channels = 20;
#else
    constexpr std::size_t k_channels = 2;
#endif

    using joined_t =
        decltype(std::declval<sketch::filter_bank<float, 2, 10>>() | std::declval<catenae::gain<float, k_channels>>());
    static_assert(sizeof(joined_t) > 0, "the type is formed");

} // namespace cf
