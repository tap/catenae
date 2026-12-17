// Copyright 2026 Timothy Place
//
// A key of a spectrum's: a key is audio, a port<S, K>.
// @relation(CAT-CONTROL-012, scope=line)
// Expect: catenae: a stage's key_port is a port<S, K>: audio it reads and does not output

#ifndef CATENAE_CF_CONTROL
#define CF_KEY_PORT catenae::spectrum<float, 1, 33>
#endif
#include "cf_key.h"
