// Copyright 2026 Timothy Place
//
// A stage that declares is_frame_synchronous, which stage_traits derives (D35).
// @relation(CAT-STAGE-004, CAT-LIB-017, scope=line)
// Expect: catenae: a stage never declares is_frame_synchronous

#ifndef CATENAE_CF_CONTROL
#define CF_MEMBERS static constexpr bool is_frame_synchronous = true;
#endif
#include "cf_stage.h"
