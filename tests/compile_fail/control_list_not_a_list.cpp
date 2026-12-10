// Copyright 2026 Timothy Place
//
// A stage whose controls is a port and not a control_list of its ports.
// @relation(CAT-STAGE-020, scope=line)
// Expect: catenae: a stage's controls is a control_list

#ifndef CATENAE_CF_CONTROL
#define CF_CONTROLS catenae::control_port<float, catenae::unit::level>
#endif
#include "cf_control.h"
