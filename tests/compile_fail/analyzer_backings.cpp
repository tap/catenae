// Copyright 2026 Timothy Place
//
// An analyzer that publishes a holder's backings: a tap binds none, so what it held would never be
// given its values.
// @relation(CAT-ANALYZER-004, scope=line)
// Expect: catenae: an analyzer takes no backing

#ifndef CATENAE_CF_CONTROL
#define CF_MEMBERS using backings = catenae::backing_list<catenae::backing_at<float, float>>;
#endif
#include "cf_analyzer.h"
