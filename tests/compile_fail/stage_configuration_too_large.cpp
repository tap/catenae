// Copyright 2026 Timothy Place
//
// A stage whose configuration holds a 516-byte table by value, one float above the 512 (D54).
// @relation(CAT-STAGE-007, CAT-LIB-018, scope=line)
// Expect: catenae: a stage's configuration is at most 512 bytes

#ifndef CATENAE_CF_CONTROL
#define CF_MEMBERS float table[129];
#endif
#include "cf_stage.h"
