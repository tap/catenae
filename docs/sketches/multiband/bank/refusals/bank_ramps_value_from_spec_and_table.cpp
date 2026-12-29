// Copyright 2026 Timothy Place

// A ramping form's design of at most 512 bytes made over a table: it is held by value.
// Expect: a ramping filter bank's design this small is held by value

#include "sketch/filter_bank.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_sections = 3;
#else
    constexpr std::size_t k_sections = 1;
#endif

    inline bool made() {
        using bank_t = sketch::filter_bank<float, 1, 10, k_sections, sketch::redesign::ramps>;
        static std::array<sketch::band_section<float>, 10 * k_sections> table{};
        return bank_t::from_spec(sketch::filter_bank_spec<float, 10>{}, table, 480).has_value();
    }

} // namespace cf
