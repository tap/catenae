// Copyright 2026 Timothy Place
//
// A weighting that takes a key: an agc's weighting runs over a copy of the audio, in chunks
// of its own.
// @relation(CAT-CONTROL-016, scope=line)
// Expect: catenae: agc<>'s weighting takes no key

#include "catenae/agc.h"
#include "catenae/gain.h"
#include "catenae_fixtures/keyed.h"

#ifdef CATENAE_CF_CONTROL
using weighting_t = catenae::gain<float, 1>;
#else
using weighting_t = catenae_fixtures::added<float, 1, 1>;
#endif
using agc_t = catenae::agc<float, 1, weighting_t>;

static_assert(sizeof(agc_t) != 0, "the leveler is formed");
