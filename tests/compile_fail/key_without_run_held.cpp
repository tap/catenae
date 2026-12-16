// Copyright 2026 Timothy Place
//
// A keyed stage with no run_held: a flush runs it with its key silent.
// @relation(CAT-STAGE-020, scope=line)
// Expect: catenae: a stage with a key or controls declares std::size_t run_held\(

#ifndef CATENAE_CF_CONTROL
#define CF_OMIT_RUN_HELD
#endif
#include "cf_key.h"
