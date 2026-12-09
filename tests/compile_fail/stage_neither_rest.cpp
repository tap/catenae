// Copyright 2026 Timothy Place
//
// A stage that neither writes reset nor declares rests_at_zero.
// @relation(CAT-STAGE-003, CAT-LIB-020, scope=line)
// Expect: or declares rests_at_zero = true: exactly one

#ifndef CATENAE_CF_CONTROL
#define CF_OMIT_REST
#endif
#include "cf_stage.h"
