// Copyright 2026 Timothy Place
//
// An inverse STFT whose hop is its whole segment: no frame is in two segments, and a window that is
// 0 at n = 0 leaves a zero sum of squares.
// @relation(CAT-STFT-004, scope=line)
// Expect: catenae: an STFT's segment is a constant FFT length of its format .*, its hop dividing it and at most half

#include "catenae/stft.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_hop = 256;
#else
    constexpr std::size_t k_hop = 512;
#endif
    using stage_t = catenae::istft<float, 512, k_hop, 1>;

} // namespace cf


static_assert(catenae::stage_traits<cf::stage_t>::opted_in, "a stage");
