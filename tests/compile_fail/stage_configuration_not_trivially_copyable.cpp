// Copyright 2026 Timothy Place
//
// A stage whose configuration has a copy constructor of its own.
// @relation(CAT-STAGE-007, CAT-LIB-018, scope=line)
// Expect: catenae: a stage's configuration is trivially copyable

#ifndef CATENAE_CF_CONTROL
#define CF_MEMBERS                                                                                                     \
    stage() noexcept = default;                                                                                        \
    stage(const stage&) noexcept {}                                                                                    \
    stage& operator=(const stage&) noexcept = default;
#endif
#include "cf_stage.h"
