// Copyright 2026 Timothy Place
//
// A stage with no `settled(state)`: whether a state of it still reads an earlier design is not known,
// so its tables could never be given back.
// @relation(CAT-EXCHANGE-005, scope=line)
// Expect: catenae: the stage an exchange serves has settled\(state\)

#include "catenae/exchange.h"
#include "catenae/table_view.h"
#include "catenae_fixtures/table_reader.h"

namespace {

    using catenae_fixtures::table_design;

    /// A gain read from a table, which does not say whether a state has settled.
    struct silent_stage {
        struct state {};

        void set_design(const table_design& d) noexcept {
            held = d;
        }

#ifdef CATENAE_CF_CONTROL
        static constexpr bool settled(const state&) noexcept {
            return true;
        }
#endif

        table_design held;
    };

} // namespace


bool taken(catenae::exchange<table_design>& designs) noexcept;


bool taken(catenae::exchange<table_design>& designs) noexcept {
    silent_stage              stage{};
    const silent_stage::state state{};
    return designs.take_into(stage, state);
}
