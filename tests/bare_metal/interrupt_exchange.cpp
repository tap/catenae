/// @file interrupt_exchange.cpp
/// @brief A timer interrupt as an exchange's audio side, the main loop as its control side: the
/// single-core deployment AOU-001 describes. Built into the exchange's image on the bare-metal legs.
//
// Copyright 2026 Timothy Place
//
// Each tick is a callback: a design taken, and a run that reads every word of every table a hop
// needs. The main loop writes tables and posts them, so a tick falls while a table is written and
// inside a post, and one that read a table being written would count its words.

#include <cstddef>
#include <cstdint>

#include <gtest/gtest.h>

#include "catenae/compiler.h"
#include "catenae/exchange.h"
#include "catenae_fixtures/table_reader.h"

namespace {

    using catenae_fixtures::change;
    using catenae_fixtures::table_design;

    constexpr std::uint32_t k_ticks = 400; // the interrupts the test waits for
    constexpr std::uint32_t k_table = 64;  // words
    constexpr std::uint32_t k_hop   = 32;

    using stage_t = catenae_fixtures::table_reader<change::fades, k_hop>;

    CATENAE_CONSTINIT catenae::exchange<table_design> s_designs;
    CATENAE_CONSTINIT catenae::exchange_slots<2> s_slots;
    std::uint32_t                                s_tables[2][k_table];
    CATENAE_CONSTINIT stage_t         s_stage{table_design{nullptr, 0u, 0u}}; // the interrupt's from here to the end
    stage_t::state                    s_states[2];
    catenae_fixtures::reading_account s_account;
    std::uint32_t                     s_taken;
    std::uint32_t                     s_ticks; // the interrupt's count: a word of its own

    /// The SysTick block of an Armv7-M or Armv8-M core (the Architecture Reference Manual's
    /// B3.3 and D1.2): control and status, reload value, current value.
    struct systick_registers {
        std::uint32_t ctrl;
        std::uint32_t load;
        std::uint32_t val;
    };

    constexpr std::uintptr_t k_systick   = 0xE000E010u;
    constexpr std::uint32_t  k_enable    = 1u; // count
    constexpr std::uint32_t  k_interrupt = 2u; // raise SysTick at zero
    constexpr std::uint32_t  k_core      = 4u; // count the processor clock

    volatile systick_registers& systick() noexcept {
        return *reinterpret_cast<volatile systick_registers*>(k_systick);
    }

    void write_table(std::uint32_t* table, std::uint32_t stamp) noexcept {
        for (std::uint32_t i = 0; i < k_table; ++i) {
            table[i] = catenae_fixtures::table_word(stamp, i);
        }
    }

    /// A callback: 24 frames of each state, so the hops' ends move through the callbacks.
    void callback() noexcept {
        s_taken += s_designs.take_into(s_stage, s_states[0], s_states[1]) ? 1u : 0u;
        for (auto& state : s_states) {
            s_stage.run(state, 24u, s_account, catenae_fixtures::wrong_words);
        }
    }

} // namespace


/// The timer's interrupt: one callback.
extern "C" void SysTick_Handler(void);


extern "C" void SysTick_Handler(void) { // the vector's name, which the startup declares weak
    const std::uint32_t done = catenae::detail::atomic_load_relaxed(s_ticks);
    if (done >= k_ticks) {
        return; // a tick already pending when the last one stopped the timer
    }
    callback();
    catenae::detail::atomic_store_release(s_ticks, done + 1u);
    if (done + 1u == k_ticks) {
        systick().ctrl = 0u; // the last tick: stop the timer
    }
}


namespace {

    // @relation(CAT-EXCHANGE-002, CAT-EXCHANGE-003, CAT-EXCHANGE-004, scope=function)
    TEST(interrupt, ATimerIsTheAudioSideOfAnExchange) {
        write_table(s_tables[0], 1u);
        s_stage.set_design(table_design{s_tables[0], k_table, 1u});
        s_stage.reset(s_states[0]);
        s_stage.reset(s_states[1]);
        s_states[1].count   = 8u; // out of step
        std::uint32_t stamp = 1u;
        std::uint32_t asked = 0;
        systick().ctrl      = 0u;
        systick().load      = 4999u; // a tick every 5,000 processor clocks
        systick().val       = 0u;
        systick().ctrl      = k_enable | k_interrupt | k_core;
        while (catenae::detail::atomic_load_acquire(s_ticks) < k_ticks) {
            const std::size_t slot = s_slots.writable_slot(s_designs);
            ++asked;
            if (slot != s_slots.none) {
                write_table(s_tables[slot], ++stamp);
                s_slots.post(s_designs, slot, table_design{s_tables[slot], k_table, stamp});
            }
        }
        for (int i = 0; i < 4; ++i) { // the timer is off: the last design taken, and its fade run out
            callback();
        }
        EXPECT_EQ(s_account.wrong, 0u) << "of " << s_account.tables << " tables read";
        EXPECT_EQ(s_stage.design().stamp, stamp);
        EXPECT_EQ(s_taken, stamp - 1u); // of two tables, one comes back only once the other's was taken
        EXPECT_GT(s_taken, k_ticks / 8u);
        EXPECT_GT(asked, s_taken);
        EXPECT_NE(s_slots.writable_slot(s_designs), s_slots.none);
    }

} // namespace
