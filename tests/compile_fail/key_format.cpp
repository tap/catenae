// Copyright 2026 Timothy Place
//
// A key in double to a float stage: a key is in its stage's own sample type.
// @relation(CAT-CONTROL-012, scope=line)
// Expect: catenae: a key is in its stage's own sample type: convert it in the chain that makes it

#ifndef CATENAE_CF_CONTROL
#define CF_KEY_PORT catenae::port<double, 1>
#endif
#include "cf_key.h"
