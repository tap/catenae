// Copyright 2026 Timothy Place
//
// A detector's filter that takes a control: it runs over the detected signal, in chunks of the
// stage's own, which are not the call's frames.
// @relation(CAT-DETECT-004, scope=line)
// Expect: catenae: a detector's filter takes no control

#include "catenae/compressor.h"
#include "catenae/gain.h"
#include "catenae_fixtures/controlled.h"

#ifdef CATENAE_CF_CONTROL
using filter_t = catenae::gain<float, 1>;
#else
using filter_t = catenae_fixtures::swept<1>;
#endif
using compressor_t = catenae::compressor<float, 1, catenae::detect::input<filter_t>>;

static_assert(sizeof(compressor_t) != 0, "the compressor is formed");
