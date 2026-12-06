// Copyright 2026 Timothy Place
//
// An agc whose weighting is 1:1 but works in blocks: a weighted frame would not arrive in the call
// that brought its input.
// @relation(CAT-AGC-028, scope=file)
// Expect: weighting is frame-synchronous

#include "catenae/agc.h"
#include "catenae/biquad.h"
#include "catenae/fft_fir.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using weighting = catenae::biquad<float, 1>;
#else
    using weighting = catenae::fft_fir<float, 1, 64>;
#endif

    static_assert(sizeof(catenae::agc<float, 1, weighting>) > 0, "the type is formed");

} // namespace cf
