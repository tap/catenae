// Copyright 2026 Timothy Place
//
// An analyzer that declares a key and an analyze that takes its view, as a stage with one does: an
// analyzer reads its input port alone, and is told that and not that its analyze is missing.
// @relation(CAT-ANALYZER-004, scope=line)
// Expect: catenae: an analyzer takes no key
// Never: declares void analyze

#ifndef CATENAE_CF_CONTROL
#define CF_OMIT_ANALYZE
#define CF_MEMBERS                                                                                                     \
    using key_port = catenae::port<float, 1>;                                                                          \
    void analyze(state&, catenae::span<const float>, catenae::span<const float>) const noexcept {}
#endif
#include "cf_analyzer.h"
