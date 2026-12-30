/// @file test_exchange.cpp
/// @brief exchange's and exchange_slots' contract on one thread (include/catenae/exchange.h).
//
// Copyright 2026 Timothy Place

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>
#include <utility>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "catenae/exchange.h"
#include "catenae/fft_fir.h"
#include "catenae/gain.h"
#include "catenae/named.h"
#include "catenae/steady.h"
#include "catenae_fixtures/stages.h"
#include "catenae_fixtures/table_reader.h"
#include "catenae_test/check_trap.h"
#include "exchange_support.h"

namespace {

    using catenae::exchange;
    using catenae::exchange_slots;
    using catenae::detail::exchange_seam;
    using catenae_fixtures::change;
    using catenae_fixtures::same_view;
    using catenae_fixtures::table_design;
    using catenae_fixtures::table_reader;

    CATENAE_CONSTINIT exchange<table_design> s_designs;
    CATENAE_CONSTINIT exchange_slots<2> s_slots;

    static_assert(std::is_trivially_destructible<exchange<table_design>>::value
                      && std::is_trivially_destructible<exchange_slots<2>>::value,
                  "a static one runs nothing at exit");
    static_assert(std::is_same<exchange<table_design>::generation, std::uint64_t>::value, "64 bits");
    static_assert(exchange_slots<3>::none == 3 && exchange_slots<3>::elsewhere == 4, "neither is a slot");

    const std::uint32_t k_tables[3][1]{};

    /// A design of the table of `slot`.
    constexpr table_design of_slot(std::size_t slot, std::uint32_t stamp) {
        return table_design{k_tables[slot], 1u, stamp};
    }

    constexpr table_design k_no_table{nullptr, 0u, 0u};

    /// A run whose tables are not read: which design a hop needs is all these tests ask.
    template <typename Stage>
    void run(const Stage& stage, typename Stage::state& state, std::uint32_t frames) {
        catenae_fixtures::reading_account account{};
        stage.run(state, frames, account, [](const table_design&) { return 0u; });
    }

    /// A stage, its state reset, an exchange and its slots.
    template <change Change, std::size_t N, std::uint32_t Hop = 4>
    struct fixture {
        using stage_type = table_reader<Change, Hop>;

        stage_type                 stage{of_slot(0, 1u)};
        typename stage_type::state state{};
        exchange<table_design>     designs;
        exchange_slots<N>          slots;

        fixture() {
            stage.reset(state);
        }

        bool take() {
            return designs.take_into(stage, state);
        }
    };

    // @relation(CAT-EXCHANGE-010, scope=function)
    TEST(exchange, IsAllZeroAtRest) {
        const std::array<unsigned char, sizeof(s_designs)> zero{};
        const std::array<unsigned char, sizeof(s_slots)>   none{};
        // As they are made: nothing has called them.
        EXPECT_EQ(std::memcmp(static_cast<const void*>(&s_designs), zero.data(), zero.size()), 0);
        EXPECT_EQ(std::memcmp(static_cast<const void*>(&s_slots), none.data(), none.size()), 0);
        s_designs.reset();
        s_slots.reset(s_designs, 0);
        exchange<table_design> fresh;
        EXPECT_FALSE(fresh.retired(0));
        table_reader<change::steps, 4>        stage{of_slot(0, 1u)};
        table_reader<change::steps, 4>::state state{};
        EXPECT_FALSE(s_designs.take_into(stage, state)); // nothing is posted
        EXPECT_EQ(std::memcmp(static_cast<const void*>(&s_designs), zero.data(), zero.size()), 0);
        EXPECT_EQ(std::memcmp(static_cast<const void*>(&s_slots), none.data(), none.size()), 0);
    }

    // @relation(CAT-EXCHANGE-001, CAT-EXCHANGE-003, scope=function)
    TEST(exchange, TheNewestIsSetOnceAndCounted) {
        fixture<change::steps, 2> f;
        EXPECT_FALSE(f.take());
        EXPECT_EQ(f.stage.design().stamp, 1u);
        EXPECT_EQ(f.designs.post(of_slot(1, 2u)), 1u);
        EXPECT_EQ(f.designs.post(of_slot(2, 3u)), 2u); // replaces the one never taken
        EXPECT_TRUE(f.take());
        EXPECT_EQ(f.stage.design().stamp, 3u);
        EXPECT_FALSE(f.take()); // nothing new
        EXPECT_EQ(f.stage.design().stamp, 3u);
        EXPECT_EQ(f.designs.post(of_slot(1, 4u)), 3u);
        EXPECT_TRUE(f.take());
        EXPECT_EQ(f.stage.design().stamp, 4u);
    }

    // A stage that steps has settled from the set, so every design before is free in that call, the
    // one replaced before it was taken among them, and the one in use is not.
    // @relation(CAT-EXCHANGE-002, CAT-EXCHANGE-003, scope=function)
    TEST(exchange, AStepRetiresInTheCallThatSets) {
        fixture<change::steps, 2> f;
        const auto                first  = f.designs.post(of_slot(1, 2u));
        const auto                second = f.designs.post(of_slot(2, 3u));
        EXPECT_FALSE(f.designs.retired(0));
        EXPECT_TRUE(f.take());
        EXPECT_TRUE(f.designs.retired(0));
        EXPECT_TRUE(f.designs.retired(first));
        EXPECT_FALSE(f.designs.retired(second));
    }

    // A stage that fades reads the design before until its hop is out, and a design that waits is
    // set after the notice of the one before it.
    // @relation(CAT-EXCHANGE-002, CAT-EXCHANGE-003, scope=function)
    TEST(exchange, AFadeRetiresOnceItsHopIsOut) {
        fixture<change::fades, 3> f;
        f.slots.post(f.designs, 1, of_slot(1, 2u));
        EXPECT_TRUE(f.take());
        run(f.stage, f.state, 3u);
        EXPECT_FALSE(f.take());
        EXPECT_FALSE(f.designs.retired(0)); // the hop in progress will read it
        f.slots.post(f.designs, 2, of_slot(2, 3u));
        EXPECT_EQ(f.slots.writable_slot(f.designs), f.slots.none);
        run(f.stage, f.state, 1u);          // the hop is out, faded to slot 1's
        EXPECT_FALSE(f.designs.retired(0)); // which the audio thread has not said yet
        EXPECT_TRUE(f.take());              // says so of slot 1's, then sets slot 2's
        EXPECT_EQ(f.stage.design().stamp, 3u);
        EXPECT_TRUE(f.designs.retired(0));
        EXPECT_FALSE(f.designs.retired(1));
        EXPECT_EQ(f.slots.writable_slot(f.designs), 0u);
    }

    // Every state named is asked: one of two still fading keeps the table.
    // @relation(CAT-EXCHANGE-002, CAT-EXCHANGE-003, scope=function)
    TEST(exchange, EveryStateNamedIsAsked) {
        fixture<change::fades, 2>                    f;
        fixture<change::fades, 2>::stage_type::state other{};
        f.stage.reset(other);
        f.designs.post(of_slot(1, 2u));
        EXPECT_TRUE(f.designs.take_into(f.stage, f.state, other));
        run(f.stage, f.state, 4u);
        EXPECT_FALSE(f.designs.take_into(f.stage, f.state, other));
        EXPECT_FALSE(f.designs.retired(0));
        run(f.stage, other, 4u);
        EXPECT_FALSE(f.designs.take_into(f.stage, f.state, other));
        EXPECT_TRUE(f.designs.retired(0));
    }

    // Two responses loaded, A in slot 0 and B in slot 1, and back to A by the design held.
    // @relation(CAT-EXCHANGE-007, scope=function)
    TEST(exchange_slots, ADesignHeldIsPostedAgainAndKeepsItsTable) {
        fixture<change::steps, 2> f;
        const table_design        a = f.stage.design();
        EXPECT_EQ(f.slots.writable_slot(f.designs), 1u); // slot 0 holds the first design's
        f.slots.post(f.designs, 1, of_slot(1, 2u));
        EXPECT_EQ(f.slots.writable_slot(f.designs), f.slots.none);
        EXPECT_TRUE(f.take());
        EXPECT_EQ(f.slots.writable_slot(f.designs), 0u);
        f.slots.post(f.designs, 0, a);
        EXPECT_EQ(f.slots.writable_slot(f.designs), f.slots.none);
        EXPECT_TRUE(f.take());
        EXPECT_EQ(f.slots.writable_slot(f.designs), 1u);
        EXPECT_TRUE(same_view(f.stage.design(), a));
    }

    // @relation(CAT-EXCHANGE-007, scope=function)
    TEST(exchange_slots, ADesignOfNoSlotLeavesEveryTableFree) {
        fixture<change::steps, 2> f;
        f.slots.post(f.designs, 1, of_slot(1, 2u));
        EXPECT_TRUE(f.take());
        f.slots.post(f.designs, f.slots.elsewhere, k_no_table);
        EXPECT_EQ(f.slots.writable_slot(f.designs), 0u); // slot 1's is the design in use
        EXPECT_TRUE(f.take());
        f.slots.post(f.designs, 0, of_slot(0, 3u));
        EXPECT_EQ(f.slots.writable_slot(f.designs), 1u);
        EXPECT_TRUE(f.take());
        // And between designs of a slot: the slots come back as they do without it.
        f.slots.post(f.designs, f.slots.elsewhere, k_no_table);
        f.slots.post(f.designs, 1, of_slot(1, 4u)); // replaces it, never taken
        EXPECT_TRUE(f.take());
        EXPECT_EQ(f.stage.design().stamp, 4u);
        EXPECT_EQ(f.slots.writable_slot(f.designs), 0u);
    }

    // Asked again a lower slot may be given; the one given first is writable still.
    // @relation(CAT-EXCHANGE-007, scope=function)
    TEST(exchange_slots, ASlotGivenStaysWritableUntilItIsPosted) {
        fixture<change::fades, 3> f;
        f.slots.post(f.designs, 1, of_slot(1, 2u));
        EXPECT_TRUE(f.take());
        EXPECT_EQ(f.slots.writable_slot(f.designs), 2u); // slot 0 is faded from
        run(f.stage, f.state, 4u);
        EXPECT_FALSE(f.take());
        EXPECT_EQ(f.slots.writable_slot(f.designs), 0u);
        f.slots.post(f.designs, 0, of_slot(0, 3u));
        EXPECT_EQ(f.slots.writable_slot(f.designs), 2u);
    }

    // The states are asked once with nothing to set, and again only where a design was set.
    // @relation(CAT-EXCHANGE-003, scope=function)
    TEST(exchange, AsksAgainOnlyOnceItHasSet) {
        struct counting {
            table_design held{of_slot(0, 1u)};
            int*         asked;

            void set_design(const table_design& d) {
                held = d;
            }

            bool settled(const int&) const {
                ++*asked;
                return false;
            }
        };
        int                    asked = 0;
        const int              state = 0;
        counting               stage{of_slot(0, 1u), &asked};
        exchange<table_design> designs;
        EXPECT_FALSE(designs.take_into(stage, state));
        EXPECT_EQ(asked, 0); // no notice is owed
        designs.post(of_slot(1, 2u));
        EXPECT_TRUE(designs.take_into(stage, state));
        EXPECT_EQ(asked, 1); // owed by the set alone
        EXPECT_FALSE(designs.take_into(stage, state));
        EXPECT_EQ(asked, 2);
        designs.post(of_slot(2, 3u));
        EXPECT_TRUE(designs.take_into(stage, state));
        EXPECT_EQ(asked, 4); // ahead of the set, and after it
        EXPECT_FALSE(designs.retired(0));
    }

    // It stops before anything is posted or reset: the exchange and the slots are as they were.
    // @relation(CAT-EXCHANGE-008, CAT-CHECK-002, scope=function)
    TEST(exchange_slots, ASlotThatIsNoneStops) {
        exchange<table_design> designs;
        exchange_slots<2>      slots;
        CATENAE_EXPECT_CHECK(catenae::check::argument_out_of_range, slots.post(designs, slots.none, k_no_table));
        CATENAE_EXPECT_CHECK(catenae::check::argument_out_of_range, slots.post(designs, 4u, k_no_table));
        table_reader<change::steps, 4>        stage{of_slot(0, 1u)};
        table_reader<change::steps, 4>::state state{};
        EXPECT_FALSE(designs.take_into(stage, state));
        slots.post(designs, 1, of_slot(1, 2u));
        CATENAE_EXPECT_CHECK(catenae::check::argument_out_of_range, slots.reset(designs, slots.none));
        CATENAE_EXPECT_CHECK(catenae::check::argument_out_of_range, slots.reset(designs, 4u));
        EXPECT_EQ(slots.writable_slot(designs), slots.none); // slot 1 was posted, and slot 0 is the first
        EXPECT_TRUE(designs.take_into(stage, state));
        EXPECT_EQ(stage.design().stamp, 2u);
        EXPECT_EQ(slots.writable_slot(designs), 0u);
        EXPECT_EQ(designs.post(of_slot(0, 3u)), 2u); // the two refused posts were none
        CATENAE_EXPECT_NO_CHECK(slots.reset(designs, slots.elsewhere));
        CATENAE_EXPECT_NO_CHECK(slots.post(designs, 1, of_slot(1, 1u)));
    }

    // With designs waiting both ways, a reset leaves both sides as they were built.
    // @relation(CAT-EXCHANGE-010, scope=function)
    TEST(exchange_slots, AResetPutsBothBackAndNamesTheFirstTable) {
        fixture<change::steps, 3> f;
        f.slots.post(f.designs, 1, of_slot(1, 2u));
        EXPECT_TRUE(f.take());                      // a notice waits
        f.slots.post(f.designs, 2, of_slot(2, 3u)); // and a design
        f.slots.reset(f.designs, 1);
        EXPECT_FALSE(f.take()); // the design that waited is lost
        EXPECT_EQ(f.stage.design().stamp, 2u);
        EXPECT_FALSE(f.designs.retired(0)); // the notice too
        EXPECT_EQ(f.slots.writable_slot(f.designs), 0u);
        f.slots.post(f.designs, 0, of_slot(0, 4u));
        EXPECT_EQ(f.slots.writable_slot(f.designs), 2u); // slot 1 holds the design in use
        EXPECT_TRUE(f.take());
        EXPECT_EQ(f.slots.writable_slot(f.designs), 1u);
        std::uint64_t most = 0;
        exchange_seam::counts(f.designs, [&](std::uint64_t g) { most = g > most ? g : most; });
        EXPECT_EQ(most, 1u);
        f.slots.reset(f.designs, f.slots.elsewhere); // no slot holds it: all are free
        EXPECT_EQ(f.slots.writable_slot(f.designs), 0u);
        f.slots.post(f.designs, 0, of_slot(0, 5u));
        EXPECT_EQ(f.slots.writable_slot(f.designs), 1u);
    }

    // A host with a record of its own: the generation of each table's last post.
    // @relation(CAT-EXCHANGE-002, CAT-EXCHANGE-010, scope=function)
    TEST(exchange, AHostKeepsItsOwnRecord) {
        fixture<change::steps, 2>    f;
        std::array<std::uint64_t, 2> posted_as{};
        for (std::uint32_t n = 1; n <= 10u; ++n) {
            const std::size_t slot = n % 2u;
            EXPECT_TRUE(n == 1u || f.designs.retired(posted_as[slot])) << n;
            posted_as[slot] = f.designs.post(of_slot(slot, n + 1u));
            EXPECT_EQ(posted_as[slot], n);
            EXPECT_FALSE(f.designs.retired(posted_as[slot]));
            EXPECT_TRUE(f.take());
        }
        f.designs.reset();
        EXPECT_FALSE(f.take());
        EXPECT_EQ(f.designs.post(of_slot(1, 20u)), 1u); // counted from 1 again
        EXPECT_FALSE(f.designs.retired(0));
    }

    // Across 2^32, and as far on as a year of a billion posts a second.
    // @relation(CAT-EXCHANGE-006, scope=function)
    TEST(exchange_slots, GenerationsPassTwoToTheThirtyTwo) {
        for (const std::uint64_t from : {std::uint64_t{0xFFFFFFFFu} - 100u, std::uint64_t{31536000000000000u}}) {
            fixture<change::steps, 2> f;
            exchange_seam::start_at(f.designs, from);
            for (std::uint32_t n = 1; n <= 200u; ++n) {
                f.slots.post(f.designs, n % 2u, of_slot(n % 2u, n));
                ASSERT_TRUE(f.take());
                ASSERT_EQ(f.stage.design().stamp, n);
                ASSERT_EQ(f.slots.writable_slot(f.designs), (n + 1u) % 2u);
            }
        }
    }

    /// The callbacks of `frames` in which `designs` designs are taken by a stage of hops of `Hop`, the
    /// control thread with a design ready before every callback; `twice` calls after the run too.
    template <change Change, std::size_t N, std::uint32_t Hop = 64>
    std::uint32_t callbacks_for(std::uint32_t designs, std::uint32_t frames, bool twice) {
        fixture<Change, N, Hop> f;
        std::uint32_t           stamp = 1, taken = 0, callbacks = 0;
        while (taken < designs && callbacks < 100u * designs) {
            const std::size_t slot = f.slots.writable_slot(f.designs);
            if (slot != f.slots.none) {
                f.slots.post(f.designs, slot, of_slot(slot, ++stamp));
            }
            taken += f.take() ? 1u : 0u;
            run(f.stage, f.state, frames);
            taken += twice && f.take() ? 1u : 0u;
            ++callbacks;
        }
        return callbacks;
    }

    // A stage that steps takes a design a callback. One that fades, with two tables, takes one every
    // second callback where a callback is a hop or longer or half of one, every third where it is two
    // thirds, since a design set ahead of a run that completes no hop waits, and one a hop at a quarter;
    // and where a callback is a hop or longer, a second call after the run, or a third table, gives it
    // one a callback.
    // @relation(CAT-EXCHANGE-011, scope=function)
    TEST(exchange_slots, TheRateDesignsPassAt) {
        for (const std::uint32_t frames : {128u, 64u, 32u, 16u}) {
            EXPECT_EQ((callbacks_for<change::steps, 2>(1000u, frames, false)), 1000u) << frames;
        }
        EXPECT_EQ((callbacks_for<change::fades, 2>(1000u, 128u, false)), 1999u);
        EXPECT_EQ((callbacks_for<change::fades, 2>(1000u, 64u, false)), 1999u);
        EXPECT_EQ((callbacks_for<change::fades, 2, 96>(1000u, 64u, false)), 2998u);
        EXPECT_EQ((callbacks_for<change::fades, 2>(1000u, 32u, false)), 2000u);
        EXPECT_EQ((callbacks_for<change::fades, 2>(1000u, 16u, false)), 3998u);
        EXPECT_EQ((callbacks_for<change::fades, 2>(1000u, 128u, true)), 1000u);
        EXPECT_EQ((callbacks_for<change::fades, 2>(1000u, 64u, true)), 1000u);
        EXPECT_EQ((callbacks_for<change::fades, 3>(1000u, 64u, false)), 1000u);
    }

    // The slots hold the numbers of before, and the generations start again below them.
    // @relation(CAT-EXCHANGE-012, scope=function)
    TEST(exchange_slots, TheExchangesOwnResetBesideThemLeavesNoSlot) {
        fixture<change::steps, 2> f;
        for (std::uint32_t n = 1; n <= 6u; ++n) {
            f.slots.post(f.designs, n % 2u, of_slot(n % 2u, n + 1u));
            EXPECT_TRUE(f.take());
        }
        f.designs.reset(); // the slots were posted as 5 and 6
        for (std::uint32_t n = 1; n <= 5u; ++n) {
            f.slots.post(f.designs, f.slots.elsewhere, k_no_table);
            EXPECT_TRUE(f.take());
            EXPECT_EQ(f.slots.writable_slot(f.designs), f.slots.none) << n;
        }
        f.slots.post(f.designs, f.slots.elsewhere, k_no_table);
        EXPECT_TRUE(f.take());
        EXPECT_EQ(f.slots.writable_slot(f.designs), 1u); // the sixth passes the slot posted as 5
    }

    // --- What it cannot see ----------------------------------------------------------------------

    // A state named that has stopped: where the stage fades it holds its last design for ever.
    // @relation(CAT-EXCHANGE-013, scope=function)
    TEST(exchange_slots, AStateThatHasStoppedKeepsEveryTableOfAFade) {
        const auto given_back = [](auto& f) {
            typename std::decay_t<decltype(f)>::stage_type::state stopped{};
            f.stage.reset(stopped);
            f.slots.post(f.designs, 1, of_slot(1, 2u));
            int times = 0;
            for (int n = 0; n < 100; ++n) {
                f.designs.take_into(f.stage, f.state, stopped);
                run(f.stage, f.state, 4u);
                times += f.slots.writable_slot(f.designs) != f.slots.none ? 1 : 0;
            }
            return times;
        };
        fixture<change::fades, 2> fades;
        fixture<change::steps, 2> steps;
        EXPECT_EQ(given_back(fades), 0);
        EXPECT_EQ(given_back(steps), 100);
    }

    /// 20 callbacks of a hop over two real tables, a table written wherever one is given, the call
    /// made on a copy of the stage, afresh in each or one that is kept. The words read that were not
    /// their design's, and the designs posted.
    template <change Change>
    std::pair<std::uint32_t, std::uint32_t> on_a_copy(bool afresh) {
        constexpr std::uint32_t k_count = 8;
        std::uint32_t           tables[2][k_count];
        const auto              write = [&](std::size_t slot, std::uint32_t stamp) {
            for (std::uint32_t i = 0; i < k_count; ++i) {
                tables[slot][i] = catenae_fixtures::table_word(stamp, i);
            }
            return table_design{tables[slot], k_count, stamp};
        };
        table_reader<Change, 8>                 stage{write(0, 1u)};
        typename table_reader<Change, 8>::state state{};
        stage.reset(state);
        exchange<table_design>            designs;
        exchange_slots<2>                 slots;
        catenae_fixtures::reading_account account{};
        table_reader<Change, 8>           kept  = stage;
        std::uint32_t                     stamp = 1;
        for (int n = 0; n < 20; ++n) {
            const std::size_t slot = slots.writable_slot(designs);
            if (slot != slots.none) {
                slots.post(designs, slot, write(slot, ++stamp));
            }
            table_reader<Change, 8> copy = stage;
            designs.take_into(afresh ? copy : kept, state);
            stage.run(state, 8u, account, catenae_fixtures::wrong_words);
        }
        return {account.wrong, stamp - 1u};
    }

    // `auto` for `auto&` in the callback: the copy never says what the stage that runs still reads.
    // @relation(CAT-EXCHANGE-013, scope=function)
    TEST(exchange_slots, ACopyOfTheStageGivesOutATableInUse) {
        EXPECT_GT((on_a_copy<change::steps>(true).first), 0u);
        EXPECT_GT((on_a_copy<change::fades>(true).first), 0u);
        EXPECT_GT((on_a_copy<change::steps>(false).first), 0u);
        const auto kept = on_a_copy<change::fades>(false);
        EXPECT_EQ(kept.first, 0u);  // one copy of a stage that fades never settles,
        EXPECT_EQ(kept.second, 1u); // so no table comes back after the first
    }

    // @relation(CAT-EXCHANGE-013, scope=function)
    TEST(exchange_slots, ADesignSetPastTheExchangeIsNotSeen) {
        fixture<change::steps, 2> steps;
        fixture<change::fades, 2> fades;
        const auto                given = [](auto& f) {
            const table_design first = f.stage.design();
            f.slots.post(f.designs, 1, of_slot(1, 2u));
            EXPECT_TRUE(f.take());
            run(f.stage, f.state, 4u);
            EXPECT_FALSE(f.take());
            f.stage.set_design(first); // not by the exchange
            return f.slots.writable_slot(f.designs);
        };
        EXPECT_EQ(given(steps), 0u); // whose table the stage reads
        EXPECT_EQ(given(fades), 0u);
    }

    // The slots take the first design's table for slot 0's until they are told.
    // @relation(CAT-EXCHANGE-013, scope=function)
    TEST(exchange_slots, AFirstDesignInAnotherSlotIsSaidByAReset) {
        fixture<change::fades, 2> f;
        f.stage.set_design(of_slot(1, 1u));
        f.stage.reset(f.state);
        EXPECT_EQ(f.slots.writable_slot(f.designs), 1u); // the table in use
        f.slots.reset(f.designs, 1);
        EXPECT_EQ(f.slots.writable_slot(f.designs), 0u);
    }

    // --- The library's stages that an exchange serves -------------------------------------------

    using convolver     = catenae::fft_fir_any<float, 2, 33, 64>;
    using filter_design = convolver::design_type;

    static_assert(noexcept(convolver::settled(std::declval<const convolver::state&>())), "it cannot fail");

    /// Whether a `T` answers `settled()` of its own state.
    template <typename T>
    constexpr bool answers() {
        return catenae::detail::k_says_settled<T, catenae::state_of<T>>;
    }

    static_assert(answers<convolver>() && answers<catenae::steady<convolver>>(), "an FFT FIR, bare and in steady");
    static_assert(!answers<catenae::gain<float, 2>>() && !answers<catenae::steady<catenae::gain<float, 2>>>(),
                  "a steady answers only where what it holds does");
    static_assert(!answers<catenae::steady<catenae::chain<catenae::gain<float, 2>, convolver>>>(),
                  "a chain has no design of its own, and no answer");

    /// The spectrum of one tap of `level`, `delay` frames late, in `table`.
    filter_design tap_design(float level, std::size_t delay, filter_design::table_type& table) {
        std::array<catenae::complex<double>, filter_design::workspace_size> workspace{};
        std::array<float, 33>                                               taps{};
        taps[delay]     = level;
        const auto made = filter_design::from_taps(
            filter_design::taps_type::from_table(taps, catenae::stage_latency{0.0f, 0.0f}), table, workspace);
        EXPECT_TRUE(static_cast<bool>(made));
        return *made;
    }

    struct room {}; // a stage's name

    /// One text of the call for a stage found in a chain by `Found`: a design is posted into the
    /// free table, taken, and heard by the run after it; the first table is then free.
    template <typename Found, typename Chain>
    void serves(Chain& strip, filter_design::table_type& first, std::size_t held_frames) {
        static filter_design::table_type second;
        static typename Chain::state     state;
        typename Chain::workspace        workspace;
        strip.reset(state);
        exchange<filter_design> designs;
        exchange_slots<2>       slots;
        const std::size_t       slot = slots.writable_slot(designs);
        ASSERT_EQ(slot, 1u);
        slots.post(designs, slot, tap_design(0.25f, 0, second));
        EXPECT_EQ(slots.writable_slot(designs), slots.none);
        EXPECT_TRUE(designs.take_into(catenae::stage<Found>(strip), strip.template stage_state<Found>(state)));
        EXPECT_EQ(catenae::stage<Found>(strip).design().table().data(), second.data());
        EXPECT_EQ(slots.writable_slot(designs), 0u);
        first.fill(filter_design::bin_type{1.0f, 1.0f}); // written while it runs: no longer read
        std::array<float, 2 * 192> in{};
        std::array<float, 2 * 192> out{};
        in[0] = 1.0f;
        const std::size_t n =
            strip.process(state, workspace, catenae::span<const float>{in}, catenae::span<float>{out});
        ASSERT_GE(n, held_frames + 1u);
        EXPECT_NEAR(out[2 * held_frames], 0.5f * 0.25f, 1e-7f); // the gain's half, the new tap's quarter
        EXPECT_FALSE(designs.take_into(catenae::stage<Found>(strip), strip.template stage_state<Found>(state)));
    }

    // @relation(CAT-FFT-FIR-008, CAT-EXCHANGE-005, scope=function)
    TEST(exchange, ServesAnFftFirInAChain) {
        filter_design::table_type first{};
        auto                      strip = catenae::gain<float, 2>{0.5f, 0u} | convolver{tap_design(1.0f, 0, first)};
        serves<convolver>(strip, first, 0);
        filter_design::table_type again{};
        auto by_name = catenae::gain<float, 2>{0.5f, 0u} | catenae::name<room>(convolver{tap_design(1.0f, 0, again)});
        serves<room>(by_name, again, 0);
    }

    // The text is the same in steady, which is found by what it holds.
    // @relation(CAT-STEADY-009, CAT-EXCHANGE-005, scope=function)
    TEST(exchange, ServesASteadyOverOneByTheSameCall) {
        filter_design::table_type first{};
        auto strip = catenae::gain<float, 2>{0.5f, 0u} | catenae::steady{convolver{tap_design(1.0f, 0, first)}};
        serves<convolver>(strip, first, 63);
        filter_design::table_type again{};
        auto                      by_name = catenae::gain<float, 2>{0.5f, 0u}
                       | catenae::steady{catenae::name<room>(convolver{tap_design(1.0f, 0, again)})};
        serves<room>(by_name, again, 63);
    }

    /// A 1:1 stage that answers `settled()` by a word of its state, for what a steady passes on.
    class saying : public catenae::one_to_one_immediate {
      public:
        using input_port  = catenae::port<float, 1>;
        using output_port = catenae::port<float, 1>;

        struct state {
            std::uint32_t reading; ///< whether it reads another design than its stage's
        };
        struct workspace {};

        static constexpr bool rests_at_zero = true;
        static constexpr bool is_in_place   = true;

        static constexpr bool settled(const state& st) noexcept {
            return st.reading == 0u;
        }

        static std::size_t run(state&, workspace&, catenae::span<const float> in, catenae::span<float> out) noexcept {
            for (std::size_t i = 0; i < in.size(); ++i) {
                out[i] = in[i];
            }
            return in.size();
        }
    };

} // namespace


template <>
struct catenae::is_stage<saying> : std::true_type {};


namespace {

    // @relation(CAT-STEADY-009, scope=function)
    TEST(exchange, ASteadyAsksItsOwnStatesPart) {
        const catenae::steady<saying>      steady{saying{}};
        catenae::steady<saying>::state     state{};
        catenae::steady<saying>::workspace workspace{};
        steady.reset(state);
        EXPECT_TRUE(steady.settled(state));
        const std::array<float, 3> in{1.0f, 2.0f, 3.0f};
        std::array<float, 3>       out{};
        EXPECT_EQ(steady.run(state, workspace, in, out), 3u);
        EXPECT_EQ(out, in);
        EXPECT_TRUE(steady.settled(state));
        state.inner.reading = 1u;
        EXPECT_FALSE(steady.settled(state));
    }

} // namespace
