// Copyright 2026 Timothy Place and the catenae contributors
// A constant bank from a table whose last row is not row 0 one input frame on: from_table's
// check fails while the constant is evaluated, and check_failed is not constexpr.
// Verifies CAT-ASYNC-BANK-004.
// Expect: check_failed
#include <array>

#include "catenae/async_bank.h"

namespace cf {
    using design = catenae::async_bank_design<float, 2, 4>;
#ifdef CATENAE_CF_CONTROL
    constexpr std::array<float, 12> k_rows = {0.0f,   0.25f,  0.5f, 0.25f, 0.125f, 0.375f,
                                              0.375f, 0.125f, 0.0f, 0.0f,  0.25f,  0.5f};
#else
    constexpr std::array<float, 12> k_rows = {0.0f,   0.25f,  0.5f, 0.25f, 0.125f, 0.375f,
                                              0.375f, 0.125f, 0.0f, 0.25f, 0.5f,   0.25f};
#endif
    constexpr design k_design = design::from_table(k_rows);
} // namespace cf

static_assert(cf::k_design.table()[1] > 0.0f, "a bank's table");
