// Copyright 2026 Timothy Place
//
// An analyzer whose window is a static const defined out of line: of the right type, and no
// constant where the type is read.
// @relation(CAT-ANALYZER-001, scope=line)
// Expect: catenae: an analyzer declares static constexpr std::size_t window_frames

#ifndef CATENAE_CF_CONTROL
#define CF_WINDOW static const std::size_t window_frames;
#endif
#include "cf_analyzer.h"
