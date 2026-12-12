// Copyright 2026 Timothy Place
//
// A detector's filter that takes a key itself: it runs over a copy, in chunks of the stage's
// own, and has no key to read.
// @relation(CAT-CONTROL-016, scope=line)
// Expect: catenae: a detector's filter takes no key

#include "catenae/compressor.h"
#include "catenae/gain.h"
#include "catenae_fixtures/keyed.h"

#ifdef CATENAE_CF_CONTROL
using filter_t = catenae::gain<float, 1>;
#else
using filter_t = catenae_fixtures::added<float, 1, 1>;
#endif
using compressor_t = catenae::compressor<float, 1, catenae::detect::input<filter_t>>;

static_assert(sizeof(compressor_t) != 0, "the compressor is formed");
