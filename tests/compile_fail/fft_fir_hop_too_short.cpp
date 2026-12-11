// Copyright 2026 Timothy Place
//
// An FFT FIR of 34 taps at a hop of 32: overlap-save keeps the last Hop samples of each window
// of 2 Hop, which are the linear convolution only while Hop is at least Taps - 1.
// @relation(CAT-FFT-FIR-DESIGN-003, scope=line)
// Expect: catenae: an FFT FIR's hop is a power of two from 2 to 32,768, at least Taps - 1

#include "catenae/fft_fir.h"
#include "catenae/stage_traits.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using stage_t = catenae::fft_fir<float, 1, 33, 32>;
#else
    using stage_t = catenae::fft_fir<float, 1, 34, 32>;
#endif
    static_assert(catenae::stage_traits<stage_t>::input_group == 32, "a hop of 32");

} // namespace cf
