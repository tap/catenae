// Copyright 2026 Timothy Place
//
// A stage that writes reset and also declares rests_at_zero.
// @relation(CAT-STAGE-003, CAT-LIB-020, scope=line)
// Expect: or declares rests_at_zero = true: exactly one

#ifndef CATENAE_CF_CONTROL
#define CF_MEMBERS                                                                                                     \
    void reset(state& st) const noexcept {                                                                             \
        st.held = 0.0f;                                                                                                \
    }
#endif
#include "cf_stage.h"
