// Copyright 2026 Timothy Place
//
// A residual suppressor with no microphone.
// @relation(CAT-RESIDUAL-SUPPRESSOR-012, scope=line)
// Expect: a residual suppressor has a reference and a microphone at least

#include "catenae/residual_suppressor.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_mics = 1;
#else
    constexpr std::size_t k_mics = 0;
#endif

    static_assert(sizeof(catenae::residual_suppressor<float, 1, k_mics, 64>) > 0, "the type is formed");

} // namespace cf
