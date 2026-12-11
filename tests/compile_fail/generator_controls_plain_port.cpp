// Copyright 2026 Timothy Place
//
// A generator whose list of controls holds a port of audio and not a control port.
// @relation(CAT-GENERATOR-004, scope=line)
// Expect: catenae: a generator's controls is a control_list of its control ports

#ifndef CATENAE_CF_CONTROL
#define CF_CONTROLS catenae::control_list<catenae::port<float, 1>>
#endif
#include "cf_generator_control.h"
