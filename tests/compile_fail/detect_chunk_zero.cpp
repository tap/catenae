// Copyright 2026 Timothy Place
//
// A compressor whose detector's chunk is no frame.
// @relation(CAT-DETECT-004, scope=line)
// Expect: a detector's chunk is at least one frame

#include "catenae/biquad.h"
#include "catenae/compressor.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_chunk = 1;
#else
    constexpr std::size_t k_chunk = 0;
#endif

    static_assert(sizeof(catenae::compressor<float, 1, catenae::detect::input<catenae::biquad<float, 1>>, k_chunk>) > 0,
                  "the type is formed");

} // namespace cf
