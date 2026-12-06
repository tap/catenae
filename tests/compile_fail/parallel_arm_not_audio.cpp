// Copyright 2026 Timothy Place
//
// An arm whose output is a wire port: parallel<> splits the channels of an audio port.
// @relation(CAT-PARALLEL-001, scope=line)
// Expect: catenae: parallel<> splits the channels of an audio port

#include "catenae/gain.h"
#include "catenae/pack.h"
#include "catenae/parallel.h"

#ifdef CATENAE_CF_CONTROL
using arm = catenae::gain<catenae::q15, 1>;
#else
using arm = catenae::pack<catenae::wire::s16le, 1>;
#endif
static_assert(catenae::parallel<arm, arm>::input_group == 1, "the type is formed");
