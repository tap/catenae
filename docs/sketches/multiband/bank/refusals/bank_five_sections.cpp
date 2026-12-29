// Copyright 2026 Timothy Place

// A band of five sections: a band-pass of order 10, past the four the designer makes.
// Expect: a band of a filter bank has 1 to 4 sections

#include "sketch/filter_bank.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_sections = 4;
#else
    constexpr std::size_t k_sections = 5;
#endif

    static_assert(sizeof(sketch::filter_bank<float, 2, 10, k_sections>) > 0, "the type is formed");

} // namespace cf
