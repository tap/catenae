// Copyright 2026 Timothy Place
//
// A stage whose state has a constructor: start-up code for a static one.
// @relation(CAT-STAGE-002, CAT-LIB-019, scope=line)
// Expect: catenae: a stage's state is a plain aggregate

#ifndef CATENAE_CF_CONTROL
#define CF_OMIT_STATE
#define CF_TYPES                                                                                                       \
    struct state {                                                                                                     \
        state() noexcept                                                                                               \
        : held(0.0f) {}                                                                                                \
        float held;                                                                                                    \
    };
#endif
#include "cf_stage.h"
