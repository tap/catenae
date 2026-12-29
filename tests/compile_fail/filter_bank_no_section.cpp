// Copyright 2026 Timothy Place
//
// A band of no section.
// @relation(CAT-FILTER-BANK-DESIGN-022, scope=line)
// Expect: catenae: a band of a filter bank has one section to four

#include "catenae/filter_bank.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t count = 1;
#else
    constexpr std::size_t count = 0;
#endif
    static_assert(sizeof(catenae::filter_bank<float, 2, 10, count>) > 0, "the type is formed");

} // namespace cf
