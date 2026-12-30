// Copyright 2026 Timothy Place
//
// No state named: a state left out may still read a table the call then gives back, so a call that
// names none is refused, where every other omission is the caller's to avoid.
// @relation(CAT-EXCHANGE-005, scope=line)
// Expect: catenae: an exchange is told every state that runs through the stage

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
    static_cast<void>(state);
    return designs.take_into(stage);
#endif
}
