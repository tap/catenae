// Copyright 2026 Timothy Place
//
// A stage with a backing inside oversample, three stages that would carry it as a chain does.
// @relation(CAT-CHAIN-031, scope=line)
// Expect: catenae: oversample runs no stage with a backing

#include "catenae/gain.h"
#include "catenae/oversample.h"
#include "catenae_fixtures/backed.h"

using lag_t = catenae_fixtures::lagged<float, 1>;

#ifdef CATENAE_CF_CONTROL
using inner_t         = catenae::gain<float, 1>;
constexpr auto k_over = catenae::oversample<2, inner_t>{inner_t{1.0f, 0}};
#else
constexpr auto k_over = catenae::oversample<2, lag_t>{lag_t({4, 8})};
#endif

static_assert(sizeof(k_over) != 0, "the oversampler is formed");
