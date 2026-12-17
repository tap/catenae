// Copyright 2026 Timothy Place
//
// A generator that declares a key: what drives a generator from a signal is a control.
// @relation(CAT-CONTROL-016, scope=line)
// Expect: catenae: a generator takes no key: what drives it from a signal is a control

#ifndef CATENAE_CF_CONTROL
#define CF_MEMBERS using key_port = catenae::port<float, 1>;
#endif
#include "cf_generator.h"
