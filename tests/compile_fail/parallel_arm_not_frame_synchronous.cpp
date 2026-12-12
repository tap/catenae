// Copyright 2026 Timothy Place
//
// An arm that writes in groups of four: parallel<> needs frame-synchronous arms.
// @relation(CAT-PARALLEL-001, scope=line)
// Expect: catenae: parallel<>'s arms are frame-synchronous

#include "catenae/gain.h"
#include "catenae/parallel.h"
#include "catenae/steady.h"
#include "catenae_fixtures/stages.h"

#ifdef CATENAE_CF_CONTROL
using arm = catenae::steady<catenae_fixtures::segmented_stage<1, 4>>;
#else
using arm = catenae_fixtures::segmented_stage<1, 4>;
#endif
static_assert(catenae::parallel<arm, catenae::gain<float, 1>, catenae::align::by_caller>::input_group == 1,
              "the type is formed");
