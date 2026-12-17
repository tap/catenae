// Copyright 2026 Timothy Place
//
// A planar key: a key is one buffer of interleaved frames.
// @relation(CAT-CONTROL-012, scope=line)
// Expect: catenae: a key is interleaved, port<S, K>; a planar key is refused

#ifndef CATENAE_CF_CONTROL
#define CF_KEY_PORT catenae::port<float, 2, catenae::layout::planar>
#endif
#include "cf_key.h"
