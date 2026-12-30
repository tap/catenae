// Copyright 2026 Timothy Place
//
// A design taken into a constant stage: the exchange sets the design it carries on the stage that
// runs, so that stage is an object its thread owns.
// @relation(CAT-EXCHANGE-005, scope=line)
// Expect: catenae: an exchange sets the stage's design, so the stage is not constant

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
    const stage_t constant = stage;
    return designs.take_into(constant, state);
#endif
}
