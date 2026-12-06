// Copyright 2026 Timothy Place
//
// An agc over one channel whose weighting writes two: its output port is not the detector's.
// @relation(CAT-AGC-027, scope=file)
// Expect: weighting writes its detector_port

#include "catenae/agc.h"
#include "catenae/mix.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using weighting = catenae::mix<float, 1, 1>;
#else
    using weighting = catenae::mix<float, 1, 2>;
#endif

    static_assert(sizeof(catenae::agc<float, 1, weighting>) > 0, "the type is formed");

} // namespace cf
