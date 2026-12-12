// Copyright 2026 Timothy Place
//
// A leveler keyed by a key of no channels: the one message that says so.
// @relation(CAT-AGC-068, scope=line)
// Expect: catenae: a detector's key has at least one channel

#include "catenae/agc.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t channels = 1;
#else
    constexpr std::size_t channels = 0;
#endif

    static_assert(sizeof(catenae::agc<float, 2, catenae::detect::key<channels>>) > 0, "the type is formed");

} // namespace cf
