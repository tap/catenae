// Copyright 2026 Timothy Place
//
// An analyzer that declares a backing and rests by the reset that takes it, as a stage with one
// does: an analyzer takes none, and is told that and not that it has no way to rest.
// @relation(CAT-ANALYZER-004, scope=line)
// Expect: catenae: an analyzer takes no backing
// Never: or declares rests_at_zero = true: exactly one

#ifndef CATENAE_CF_CONTROL
#define CF_OMIT_REST
#define CF_MEMBERS                                                                                                     \
    using backing_value = float;                                                                                       \
    std::size_t backing_size() const noexcept {                                                                        \
        return 4;                                                                                                      \
    }                                                                                                                  \
    void reset(state&, catenae::span<float>) const noexcept {}
#endif
#include "cf_analyzer.h"
