// Copyright 2026 Timothy Place
//
// A stage that declares an empty list of controls and no run: it takes no control, so it runs as
// a stage with no controls member does.
// @relation(CAT-STAGE-020, scope=line)
// Expect: catenae: a stage declares std::size_t run\(state&, workspace&, input_view, output_view\)

#ifndef CATENAE_CF_CONTROL
#define CF_CONTROLS catenae::control_list<>
#define CF_OMIT_RUN
#endif
#include "cf_control.h"
