// Copyright 2026 Timothy Place
//
// A stage that runs, takes a control, and reads its input in groups of two frames.
// @relation(CAT-STAGE-020, scope=line)
// Expect: catenae: a stage that takes a key or a control is frame-synchronous, input_group 1

#ifndef CATENAE_CF_CONTROL
#define CF_INPUT_GROUP 2
#endif
#include "cf_control.h"
