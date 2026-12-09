// Copyright 2026 Timothy Place
//
// A junction whose state starts its indices with default member initialisers.
// @relation(CAT-JUNCTION-002, CAT-LIB-019, scope=line)
// Expect: catenae: a junction's state is a plain aggregate

#ifndef CATENAE_CF_CONTROL
#define CF_OMIT_STATE
#define CF_TYPES                                                                                                       \
    struct state {                                                                                                     \
        float         held[8];                                                                                         \
        std::uint32_t written = 0;                                                                                     \
        std::uint32_t read    = 0;                                                                                     \
    };
#endif
#include "cf_junction.h"
