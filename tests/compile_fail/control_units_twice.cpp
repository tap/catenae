// Copyright 2026 Timothy Place
//
// A stage with two controls of one unit: the call names a control by its stage and its unit.
// @relation(CAT-STAGE-020, scope=line)
// Expect: catenae: a stage's controls are each of a unit of its own

#ifndef CATENAE_CF_CONTROL
#define CF_SECOND_VIEW
#define CF_CONTROLS                                                                                                    \
    catenae::control_list<catenae::control_port<float, catenae::unit::level>,                                          \
                          catenae::control_port<float, catenae::unit::level>>
#endif
#include "cf_control.h"
