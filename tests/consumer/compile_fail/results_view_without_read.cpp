// Copyright 2026 Timothy Place
//
// A result that is an array of spans, given to the analyzer's checks without a function that says
// what it reads: its bytes are addresses. One span is read as the values it views, and compiles.
// @relation(CAT-OUTSIDE-004, scope=line)
// Expect: a result that holds a view is given a function that reads what it says

#include <array>

#include "catenae/span.h"
#include "catenae_test/analyzer_harness.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using result_t = catenae::span<const float>;
#else
    using result_t = std::array<catenae::span<const float>, 2>;
#endif
    static_assert(sizeof(decltype(catenae_test::result_values{}(result_t{}))) != 0, "what the result says");

} // namespace cf
