// Copyright 2026 Timothy Place
//
// A generator with two controls of one unit: the call names a control by its stage and its unit.
// @relation(CAT-GENERATOR-004, scope=line)
// Expect: catenae: a generator's controls are each of a unit of its own

#ifndef CATENAE_CF_CONTROL
#define CF_SECOND_VIEW
#define CF_CONTROLS                                                                                                    \
    catenae::control_list<catenae::control_port<float, catenae::unit::level>,                                          \
                          catenae::control_port<float, catenae::unit::level>>
#endif
#include "cf_generator_control.h"
