// Copyright 2026 Timothy Place
//
// A stage with a control in a band: a holder of bands carries no control.
// @relation(CAT-EACH-BAND-003, CAT-CONTROL-008, scope=line)
// Expect: catenae: each_band<> carries no control: a stage in a band moves by its design, between calls
// Never: catenae: each_band<>( carries no key| aligns| splits|'s bands)

#include "catenae/each_band.h"
#include "catenae/gain.h"
#include "catenae/svf.h"

#ifdef CATENAE_CF_CONTROL
using band = catenae::svf<float, 1>;
#else
using band = catenae::svf<float, 1, 1, catenae::svf_control::frequency>;
#endif
using held = catenae::each_band_by_caller<catenae::gain<float, 1>, band, catenae::gain<float, 1>>;
static_assert(held::bands == 3, "the type is formed");
