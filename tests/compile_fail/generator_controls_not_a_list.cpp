// Copyright 2026 Timothy Place
//
// A generator whose controls is a port and not a control_list of its ports.
// @relation(CAT-GENERATOR-004, scope=line)
// Expect: catenae: a generator's controls is a control_list of its control ports

#ifndef CATENAE_CF_CONTROL
#define CF_CONTROLS catenae::control_port<float, catenae::unit::level>
#endif
#include "cf_generator_control.h"
