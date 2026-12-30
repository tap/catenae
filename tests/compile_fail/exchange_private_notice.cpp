// Copyright 2026 Timothy Place
//
// The audio thread's notice sent by itself, past `take_into()`: the pieces of the call are private,
// since a notice sent on an answer asked before the last set would give back a table still read.
// @relation(CAT-EXCHANGE-003, scope=line)
// Expect: (is private|cannot access private member|private member)

#include "catenae/exchange.h"
#include "catenae_fixtures/table_reader.h"

namespace {

    using catenae_fixtures::table_design;
    using stage_t = catenae_fixtures::table_reader<catenae_fixtures::change::fades, 8>;

} // namespace


bool taken(catenae::exchange<table_design>& designs, stage_t& stage, const stage_t::state& state) noexcept;


bool taken(catenae::exchange<table_design>& designs, stage_t& stage, const stage_t::state& state) noexcept {
#ifdef CATENAE_CF_CONTROL
    return designs.take_into(stage, state);
#else
    designs.retire_if_settled(stage, state);
    return true;
#endif
}
