// Copyright 2026 Timothy Place
//
// An exchange of a design with a copy constructor of its own: its bytes are what crosses.
// @relation(CAT-EXCHANGE-005, scope=line)
// Expect: catenae: an exchange carries a trivially copyable, trivially destructible design

#include <type_traits>

#include "catenae/exchange.h"
#include "catenae/table_view.h"

namespace cf {

    /// A design that views a table, and counts its copies.
    struct counted {
        const float* table  = nullptr;
        int          copies = 0;

        constexpr counted() noexcept = default;

#ifndef CATENAE_CF_CONTROL
        constexpr counted(const counted& other) noexcept
        : table(other.table)
        , copies(other.copies + 1) {}

        counted& operator=(const counted&) noexcept = default;
#endif
    };

} // namespace cf


template <>
struct catenae::holds_view<cf::counted> : std::true_type {};

bool given_back(catenae::exchange<cf::counted>& designs) noexcept;


bool given_back(catenae::exchange<cf::counted>& designs) noexcept {
    return designs.retired(1u);
}
