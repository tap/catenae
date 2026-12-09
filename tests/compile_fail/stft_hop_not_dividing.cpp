// Copyright 2026 Timothy Place
//
// An STFT of segments of 512 frames, one every 100: the hop does not divide the segment.
// @relation(CAT-STFT-004, scope=line)
// Expect: catenae: an STFT's segment is a constant FFT length of its format .*, its hop dividing it

#include "catenae/stft.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_hop = 128;
#else
    constexpr std::size_t k_hop = 100;
#endif
    using stage_t = catenae::stft<float, 512, k_hop, 1>;

} // namespace cf


static_assert(catenae::stage_traits<cf::stage_t>::opted_in, "a stage");
