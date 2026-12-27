// Copyright 2026 Timothy Place
//
// An analyzer whose hop is 0 frames: a result completes every hop_frames, so a hop is at least 1.
// @relation(CAT-ANALYZER-005, scope=line)
// Expect: catenae: an analyzer's hop_frames is at least 1

#ifndef CATENAE_CF_CONTROL
#define CF_HOP_FRAMES 0
#endif
#include "cf_analyzer.h"
