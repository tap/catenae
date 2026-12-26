// Copyright 2026 Timothy Place
//
// An analyzer whose hop is a const member its constructor sets: of the right type and no constant,
// so it is told how to declare one, and not by the compiler's own words for the constant it is not.
// @relation(CAT-ANALYZER-001, scope=line)
// Expect: catenae: an analyzer declares static constexpr std::size_t hop_frames
// Never: non-static data member

#ifndef CATENAE_CF_CONTROL
#define CF_HOP const std::size_t hop_frames = 4;
#endif
#include "cf_analyzer.h"
