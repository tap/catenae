// Copyright 2026 Timothy Place
//
// A stage that leaves out a member of section 3.2: max_lead.
// @relation(CAT-STAGE-001, CAT-LIB-017, scope=line)
// Expect: catenae: a stage declares static constexpr ratio max_lead

#ifndef CATENAE_CF_CONTROL
#define CF_OMIT_MAX_LEAD
#endif
#include "cf_stage.h"
