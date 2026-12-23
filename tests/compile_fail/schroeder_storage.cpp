// Copyright 2026 Timothy Place
//
// @relation(CAT-SCHROEDER-005, scope=line)
// Expect: Schroeder storage outside the address range

#include "catenae/schroeder_allpass.h"

#ifdef CATENAE_CF_CONTROL
constexpr std::size_t channels = 2;
#else
// Even if the samples alone fit, the cursor needs space too.
constexpr std::size_t channels = static_cast<std::size_t>(std::numeric_limits<std::ptrdiff_t>::max()) / sizeof(float);
#endif
using section = catenae::schroeder_allpass<float, channels, 1>;
static_assert(sizeof(section) > 0);
