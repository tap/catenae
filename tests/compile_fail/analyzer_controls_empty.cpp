// Copyright 2026 Timothy Place
//
// An analyzer that declares an empty list of controls: the declaration is refused, not its length.
// @relation(CAT-ANALYZER-004, scope=line)
// Expect: catenae: an analyzer takes no control

#ifndef CATENAE_CF_CONTROL
#define CF_MEMBERS using controls = catenae::control_list<>;
#endif
#include "cf_analyzer.h"
