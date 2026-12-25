// Copyright 2026 Timothy Place

// A constant bank over a table it views, 31 rows, whose last row's held word is not its own row's:
// from_table()'s check fails while the constant is evaluated, and check_failed is not constexpr.
// Expect: check_failed

#include <array>
#include <cstddef>

#include "sketch/filter_bank.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr float k_spoil = 1.0f;
#else
    constexpr float k_spoil = 1.5f;
#endif

    constexpr std::array<sketch::band_section<float>, 31> rows() noexcept {
        std::array<sketch::band_section<float>, 31> out{};
        float                                       g = 0.002f;
        for (std::size_t i = 0; i < 31; ++i) {
            const sketch::pair<float> derived = sketch::two_pole_derived(g, 0.25f);
            out[i]                            = {g, 0.25f, 0.25f, derived[0], derived[1]};
            g                                 = g * 1.25f;
        }
        out[30].a1 = out[30].a1 * k_spoil;
        return out;
    }

    constexpr std::array<sketch::band_section<float>, 31> k_rows = rows();
    constexpr sketch::filter_bank_numbers                 k_numbers{};

    static_assert(!sketch::filter_bank_design<float, 31, 1>::holds_by_value, "a view of the table");
    constexpr sketch::filter_bank<float, 1, 31> k_bank{
        sketch::filter_bank_design<float, 31, 1>::from_table(k_rows, k_numbers)};

} // namespace cf


static_assert(cf::k_bank.design().section(30, 0).k > 0.0f, "a table a stage runs");
