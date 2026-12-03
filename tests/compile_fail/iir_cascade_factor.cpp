// Copyright 2026 Timothy Place and the catenae contributors
// A recursive cascade by 32: its first stage would need the design divisor 16, which the
// generated designs do not cover.
// Verifies CAT-IIR-HALFBAND-003.
// Expect: a recursive cascade is by 2, 4, 8 or 16
#include "catenae/iir_halfband.h"

namespace cf {
#ifdef CATENAE_CF_CONTROL
    using chain = catenae::iir_down_by<float, 2, 16>;
#else
    using chain = catenae::iir_down_by<float, 2, 32>;
#endif
    static_assert(catenae::stage_traits<chain>::opted_in, "a stage");
} // namespace cf
