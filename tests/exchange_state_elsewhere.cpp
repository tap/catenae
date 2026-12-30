/// @file exchange_state_elsewhere.cpp
/// @brief A state that runs on another thread than the one that names it to an exchange: a data
/// race. Built and run only under the thread sanitizer, by a check that passes only on its report.
//
// Copyright 2026 Timothy Place
//
// `take_into()` sets the design the stage runs with and asks each state whether it has settled, so
// every state named runs on the thread that makes the call (AOU-028, CAT-EXCHANGE-013). Here one runs
// on a thread of its own, through a constant stage of its own, so that the only thing the two threads
// share is the state that is named: with it left out of the call there is no report.

#include <cstdint>
#include <cstdio>
#include <thread>

#include "catenae/exchange.h"
#include "catenae_fixtures/table_reader.h"

namespace {

    using catenae_fixtures::table_design;
    using stage_t = catenae_fixtures::table_reader<catenae_fixtures::change::fades, 8>;

    const std::uint32_t             k_words[2]{};
    catenae::exchange<table_design> s_designs;

} // namespace


int main() {
    stage_t                           stage{table_design{k_words, 1u, 0u}};
    stage_t::state                    named{};
    stage_t::state                    elsewhere{};
    catenae_fixtures::reading_account account{};
    catenae_fixtures::reading_account unread{};
    stage.reset(named);
    const stage_t other_stage{table_design{k_words, 1u, 0u}};
    other_stage.reset(elsewhere);
    std::thread other([&] {
        for (int i = 0; i < 1000; ++i) {
            other_stage.run(elsewhere, 4u, account, [](const table_design&) { return 0u; });
        }
    });
    int         set = 0;
    for (std::uint32_t i = 0; i < 1000u; ++i) { // both sides of the exchange: the other thread is the point
        s_designs.post(table_design{k_words + i % 2u, 1u, 0u});
        set += s_designs.take_into(stage, named, elsewhere) ? 1 : 0;
        stage.run(named, 8u, unread, [](const table_design&) { return 0u; });
    }
    other.join();
    std::printf("designs set: %d\n", set);
    return 0;
}
