// Copyright 2026 Timothy Place
//
// An analyzer that leaves out results_ready.
// @relation(CAT-ANALYZER-001, scope=file)
// Expect: catenae: an analyzer declares std::uint32_t results_ready

#ifndef CATENAE_CF_CONTROL
#define CF_OMIT_RESULTS_READY
#endif
#include "cf_analyzer.h"
