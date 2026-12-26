// Copyright 2026 Timothy Place
//
// An analyzer that declares a control and an analyze that takes its view, as a stage with one does:
// an analyzer takes none, and is told that and not that its analyze is missing.
// @relation(CAT-ANALYZER-004, scope=line)
// Expect: catenae: an analyzer takes no control
// Never: declares void analyze

#ifndef CATENAE_CF_CONTROL
#define CF_OMIT_ANALYZE
#define CF_MEMBERS                                                                                                     \
    using controls = catenae::control_list<catenae::control_port<float, catenae::unit::level>>;                        \
    void analyze(state&, catenae::span<const float>, catenae::span<const float>) const noexcept {}
#endif
#include "cf_analyzer.h"
