// Copyright 2026 Timothy Place
//
// The coupled Kalman core over three references, which it has not been measured at.
// @relation(CAT-CANCELLER-061, scope=line)
// Expect: coupled_kalman takes two references at most

#include "catenae/canceller.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t refs = 2;
#else
    constexpr std::size_t refs = 3;
#endif

    static_assert(sizeof(catenae::canceller<float, refs, 1, 64, 2, catenae::coupled_kalman>) > 0, "the type is formed");

} // namespace cf
