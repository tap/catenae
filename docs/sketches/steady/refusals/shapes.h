/// @file shapes.h
/// @brief The stages the refusals are written over.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_SKETCHES_STEADY_SHAPES_H
#define CATENAE_SKETCHES_STEADY_SHAPES_H

#include <vector>

#include "catenae/catenae.h"
#include "catenae_fixtures/backed.h"
#include "catenae_fixtures/controlled.h"
#include "catenae_fixtures/stages.h"

using catenae::steady;
using catenae::operator|;
using gain_t   = catenae::gain<float, 2>;
using delay_t  = catenae::delay<float, 2, 7>;
using lag_t    = catenae_fixtures::lagged<float, 2>;
using region_t = catenae_fixtures::segmented_stage<2, 32>;
using swept_t  = catenae_fixtures::swept<2>;

struct first;
struct second;

constexpr gain_t k_gain{0.5f, 0};

inline lag_t lag() {
    return lag_t({4, 8});
}

template <typename Chain, typename... Backings>
void reset(const Chain& c, const Backings&... bs) {
    catenae::memory_of<Chain> m{};
    c.reset(m, bs...);
}

#endif // CATENAE_SKETCHES_STEADY_SHAPES_H
