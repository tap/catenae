// Copyright 2026 Timothy Place
//
// A filter bank of no channel.
// @relation(CAT-FILTER-BANK-001, scope=line)
// Expect: catenae: a filter bank has a channel or more

#include "catenae/filter_bank.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t count = 1;
#else
    constexpr std::size_t count = 0;
#endif
    static_assert(sizeof(catenae::filter_bank<float, count, 10>) > 0, "the type is formed");

} // namespace cf
