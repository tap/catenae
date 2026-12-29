// Copyright 2026 Timothy Place

// A constant bank that holds its table, two rows, whose second row's damping is under the kernel's
// least: from_table()'s check fails while the constant is evaluated, and check_failed is not
// constexpr.
// Expect: check_failed

#include <array>

#include "sketch/filter_bank.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr float k_k = 0.25f;
#else
    constexpr float k_k = 0.001f;
#endif

    constexpr sketch::band_section<float> row(float g, float k) noexcept {
        const sketch::pair<float> derived = sketch::two_pole_derived(g, k);
        return {g, k, k, derived[0], derived[1]};
    }

    constexpr std::array<sketch::band_section<float>, 2> k_rows = {row(0.01f, 0.25f), row(0.02f, k_k)};
    constexpr sketch::filter_bank_numbers                k_numbers{};

    static_assert(sketch::filter_bank_design<float, 2, 1>::holds_by_value, "held by value");
    constexpr sketch::filter_bank<float, 1, 2> k_bank{
        sketch::filter_bank_design<float, 2, 1>::from_table(k_rows, k_numbers)};

} // namespace cf


static_assert(cf::k_bank.design().section(1, 0).k > 0.0f, "a table a stage runs");
