// Copyright 2026 Timothy Place
//
// A generator with a control and no held form: a flush has nothing to run.
// @relation(CAT-GENERATOR-004, scope=line)
// Expect: catenae: a generator with controls declares void generate_held

#ifndef CATENAE_CF_CONTROL
#define CF_OMIT_GENERATE_HELD
#endif
#include "cf_generator_control.h"
