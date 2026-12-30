// Copyright 2026 Timothy Place
//
// One table: the design in use views it for as long as no other is settled on, so it never comes back.
// @relation(CAT-EXCHANGE-009, scope=line)
// Expect: catenae: an exchange needs two tables, one to read and one to write

#include <cstddef>

#include "catenae/exchange.h"
#include "catenae_fixtures/table_reader.h"

#ifdef CATENAE_CF_CONTROL
using slots_t = catenae::exchange_slots<2>;
#else
using slots_t = catenae::exchange_slots<1>;
#endif

std::size_t writable(slots_t& slots, catenae::exchange<catenae_fixtures::table_design>& designs) noexcept;


std::size_t writable(slots_t& slots, catenae::exchange<catenae_fixtures::table_design>& designs) noexcept {
    return slots.writable_slot(designs);
}
