// Copyright 2026 Timothy Place
//
// A stereo compressor whose detector's filter reads one channel: its input port is not the
// detected signal's.
// @relation(CAT-DETECT-004, scope=line)
// Expect: a detector's filter reads the detected signal's port

#include "catenae/biquad.h"
#include "catenae/compressor.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using filter = catenae::biquad<float, 2>;
#else
    using filter = catenae::biquad<float, 1>;
#endif

    static_assert(sizeof(catenae::compressor<float, 2, catenae::detect::input<filter>>) > 0, "the type is formed");

} // namespace cf
