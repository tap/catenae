// Copyright 2026 Timothy Place
//
// The outside library's own refusal, made a case by catenae_add_compile_fail_cases: a trim of no
// channels does not compile, and a trim of one does.
// @relation(CAT-OUTSIDE-002, scope=line)
// Expect: outside: trim takes one channel or more

#include <cstddef>

#include "outside/trim.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_channels = 1;
#else
    constexpr std::size_t k_channels = 0;
#endif
    static_assert(outside::trim<k_channels>::is_in_place, "the type is formed");

} // namespace cf
