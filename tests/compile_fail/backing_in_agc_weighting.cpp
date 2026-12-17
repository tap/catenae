// Copyright 2026 Timothy Place
//
// A weighting with a backing: an agc's weighting owns its state.
// @relation(CAT-CHAIN-031, scope=line)
// Expect: catenae: agc<>'s weighting takes no backing

#include "catenae/agc.h"
#include "catenae/gain.h"
#include "catenae_fixtures/backed.h"

using lag_t = catenae_fixtures::lagged<float, 1>;

#ifdef CATENAE_CF_CONTROL
using weighting_t = catenae::gain<float, 1>;
#else
using weighting_t = lag_t;
#endif

using agc_t = catenae::agc<float, 1, weighting_t>;

static_assert(sizeof(agc_t) != 0, "the leveler is formed");
