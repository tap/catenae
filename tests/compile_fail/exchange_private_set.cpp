// Copyright 2026 Timothy Place
//
// A waiting design set by itself, past `take_into()`: the pieces of the call are private, since a
// set made without the questions that go with it would give back no table of a stage that steps.
// @relation(CAT-EXCHANGE-003, scope=line)
// Expect: (is private|cannot access private member|private member)

#include "catenae/exchange.h"
#include "catenae_fixtures/table_reader.h"

namespace {

    using catenae_fixtures::table_design;
    using stage_t = catenae_fixtures::table_reader<catenae_fixtures::change::steps, 8>;

} // namespace


bool taken(catenae::exchange<table_design>& designs, stage_t& stage, const stage_t::state& state) noexcept;


bool taken(catenae::exchange<table_design>& designs, stage_t& stage, const stage_t::state& state) noexcept {
#ifdef CATENAE_CF_CONTROL
    return designs.take_into(stage, state);
#else
    static_cast<void>(state);
    return designs.set_newest(stage);
#endif
}
