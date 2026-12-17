// Copyright 2026 Timothy Place
//
// A stage with a control inside oversample: it runs behind an up2, at a rate that is not the
// call's.
// @relation(CAT-OVERSAMPLE-004, CAT-CONTROL-008, scope=line)
// Expect: catenae: a stage that takes a control or a key follows only frame-synchronous stages of ratio 1

#include "catenae/gain.h"
#include "catenae/oversample.h"
#include "catenae_fixtures/controlled.h"

#ifdef CATENAE_CF_CONTROL
using inner_t         = catenae::gain<float, 1>;
constexpr auto k_over = catenae::oversample<2, inner_t>{inner_t{1.0f, 0}};
#else
using inner_t         = catenae_fixtures::swept<1>;
constexpr auto k_over = catenae::oversample<2, inner_t>{inner_t{}};
#endif

static_assert(sizeof(k_over) != 0, "the oversampler is formed");
