// Copyright 2026 Timothy Place
//
// A stage with a key in a band: a holder of bands carries no key.
// @relation(CAT-EACH-BAND-003, CAT-CONTROL-016, scope=line)
// Expect: catenae: each_band<> carries no key: a stage in a band hears its own band alone
// Never: catenae: each_band<>( carries no control| aligns| splits|'s bands)

#include "catenae/each_band.h"
#include "catenae/gain.h"
#include "catenae_fixtures/keyed.h"

#ifdef CATENAE_CF_CONTROL
using band = catenae::gain<float, 1>;
#else
using band = catenae_fixtures::added<float, 1, 1>;
#endif
using held = catenae::each_band_by_caller<catenae::gain<float, 1>, band, catenae::gain<float, 1>>;
static_assert(held::bands == 3, "the type is formed");
