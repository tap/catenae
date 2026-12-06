// Copyright 2026 Timothy Place
//
// A recursive cascade by 32: its first stage would need the design divisor 16, which the
// generated designs do not cover.
// @relation(CAT-IIR-CASCADE-001, scope=line)
// Expect: a recursive cascade is by 2, 4, 8 or 16, or by 3, 6, 12 or 24

#include "catenae/iir_cascade.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using chain = catenae::iir_down_by<float, 2, 16>;
#else
    using chain = catenae::iir_down_by<float, 2, 32>;
#endif
    static_assert(catenae::stage_traits<chain>::opted_in, "a stage");

} // namespace cf
