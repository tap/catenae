// Copyright 2026 Timothy Place
//
// A stereo leveler keyed by a mono key whose weighting reads two channels: a weighting over a key
// reads the key's port, its detector_port, not the audio's.
// @relation(CAT-AGC-068, scope=line)
// Expect: weighting reads its detector_port

#include "catenae/agc.h"
#include "catenae/gain.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using weighting = catenae::gain<float, 1>;
#else
    using weighting = catenae::gain<float, 2>;
#endif

    static_assert(sizeof(catenae::agc<float, 2, catenae::detect::key<1, weighting>>) > 0, "the type is formed");

} // namespace cf
