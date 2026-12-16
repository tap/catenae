// Copyright 2026 Timothy Place
//
// A keyed stage that reads its input in groups of 4: a key is read a frame at a time.
// @relation(CAT-STAGE-020, scope=line)
// Expect: catenae: a stage that takes a key or a control is frame-synchronous, input_group 1

#ifndef CATENAE_CF_CONTROL
#define CF_INPUT_GROUP 4
#endif
#include "cf_key.h"
