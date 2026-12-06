// Copyright 2026 Timothy Place
//
// An analyzer that declares an output port: tap<> passes the audio through, so it has none.
// @relation(CAT-ANALYZER-001, scope=line)
// Expect: catenae: an analyzer has no output port

#ifndef CATENAE_CF_CONTROL
#define CF_MEMBERS using output_port = catenae::port<float, 1>;
#endif
#include "cf_analyzer.h"
