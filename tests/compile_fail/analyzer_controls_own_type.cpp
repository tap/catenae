// Copyright 2026 Timothy Place
//
// An analyzer with a type of its own named controls: the name is reserved, whatever it names. Under
// another name the type compiles.
// @relation(CAT-ANALYZER-004, scope=line)
// Expect: catenae: an analyzer takes no control

#ifdef CATENAE_CF_CONTROL
#define CF_MEMBERS                                                                                                     \
    struct settings {                                                                                                  \
        float threshold;                                                                                               \
    };
#else
#define CF_MEMBERS                                                                                                     \
    struct controls {                                                                                                  \
        float threshold;                                                                                               \
    };
#endif
#include "cf_analyzer.h"
