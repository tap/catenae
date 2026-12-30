/// @file test_exchange_threads.cpp
/// @brief An exchange between two real threads (include/catenae/exchange.h).
//
// Copyright 2026 Timothy Place
//
// The control thread asks for a table, writes it and posts a design of it, thousands of times; the
// audio thread takes designs and runs, reading every word of every table a hop needs. A word that
// is not its design's is counted, and under the thread sanitizer a table read while it is written
// is a report. Nothing but the exchange carries anything between the two while they run: the audio
// thread is told the last design's stamp by an atomic word, stored relaxed once it is posted.
//
// A side that never goes on is caught by a clock, in the test's own words: the control thread's while
// it waits for a table, and the audio thread's once the last design is posted.

#include <cstddef>
#include <cstdint>

#include <gtest/gtest.h>

#include "catenae/exchange.h"

#if defined(CATENAE_TEST_THREADS)

#include <array>
#include <atomic>
#include <chrono>
#include <cstring>
#include <memory>
#include <thread>
#include <tuple>

#include "catenae/fft_fir.h"
#include "catenae/steady.h"
#include "catenae_fixtures/table_reader.h"
#include "catenae_test/audio_path.h"

namespace {

    using catenae_fixtures::change;
    using catenae_fixtures::reading_account;
    using catenae_fixtures::table_design;
    using catenae_fixtures::table_word;

#if defined(CATENAE_TEST_EMULATED)
    constexpr std::uint32_t k_designs = 1000;
#else
    constexpr std::uint32_t k_designs = 10000;
#endif
    constexpr std::uint32_t k_table = 1000; // words
    constexpr std::uint32_t k_hop   = 64;
    constexpr auto          k_stall = std::chrono::seconds(240); // with no table given back

    /// A generator of its own a thread: xorshift.
    struct numbers {
        std::uint32_t x;

        std::uint32_t below(std::uint32_t n) noexcept {
            x ^= x << 13u;
            x ^= x >> 17u;
            x ^= x << 5u;
            return x % n;
        }
    };

    /// Asks `writable` until it gives a slot under `n`; `n` where none came in k_stall.
    template <typename Writable>
    std::size_t wait_for_slot(std::size_t n, Writable&& writable) {
        std::size_t slot = writable();
        if (slot < n) {
            return slot;
        }
        const auto until = std::chrono::steady_clock::now() + k_stall;
        while (slot >= n && std::chrono::steady_clock::now() < until) {
            std::this_thread::yield();
            slot = writable();
        }
        return slot < n ? slot : n;
    }

    template <std::size_t N>
    struct shared {
        catenae::exchange<table_design> designs;
        std::uint32_t                   tables[N][k_table];
        std::uint32_t                   constant[k_table]; // no slot's
        std::atomic<std::uint32_t>      last{0u};          // the last design's stamp, once it is posted
        std::atomic<bool>               stalled{false};
    };

    void write_table(std::uint32_t* table, std::uint32_t stamp) noexcept {
        for (std::uint32_t i = 0; i < k_table; ++i) {
            table[i] = table_word(stamp, i);
        }
    }

    /// The host's record by the library's slots.
    template <std::size_t N>
    struct by_slots {
        catenae::exchange_slots<N> slots;

        static constexpr std::size_t elsewhere = catenae::exchange_slots<N>::elsewhere;

        void first(catenae::exchange<table_design>& designs, std::size_t slot) noexcept {
            slots.reset(designs, slot);
        }

        std::size_t writable(catenae::exchange<table_design>& designs) noexcept {
            return slots.writable_slot(designs);
        }

        void post(catenae::exchange<table_design>& designs, std::size_t slot, const table_design& d) noexcept {
            slots.post(designs, slot, d);
        }
    };

    /// And by its own: the generation each table was last posted as, and whether it ever was.
    template <std::size_t N>
    struct by_generations {
        std::array<std::uint64_t, N> posted_as{};
        std::array<bool, N>          posted{};

        static constexpr std::size_t elsewhere = N + 1u;

        void first(catenae::exchange<table_design>&, std::size_t slot) noexcept {
            if (slot < N) {
                posted[slot] = true; // as generation 0
            }
        }

        /// The highest given back, or never posted; `N` for none.
        std::size_t writable(catenae::exchange<table_design>& designs) noexcept {
            for (std::size_t slot = N; slot-- > 0u;) {
                if (!posted[slot] || designs.retired(posted_as[slot])) {
                    return slot;
                }
            }
            return N;
        }

        void post(catenae::exchange<table_design>& designs, std::size_t slot, const table_design& d) noexcept {
            const auto g = designs.post(d);
            if (slot < N) {
                posted_as[slot] = g;
                posted[slot]    = true;
            }
        }
    };

    /// The control thread: k_designs tables written and posted, and now and then a design it holds
    /// posted again, or one of no slot. Returns the tables posted.
    template <std::size_t N, typename Record>
    std::uint32_t control(shared<N>& s, Record& record) {
        numbers       random{0x9E3779B9u};
        table_design  held[N]{};
        std::uint32_t stamp = 1u;
        for (std::uint32_t n = 0; n < k_designs; ++n) {
            const std::size_t slot = wait_for_slot(N, [&] { return record.writable(s.designs); });
            if (slot == N) {
                s.stalled.store(true, std::memory_order_relaxed);
                return n;
            }
            ++stamp;
            write_table(s.tables[slot], stamp);
            held[slot] = table_design{s.tables[slot], k_table, stamp};
            record.post(s.designs, slot, held[slot]);
            table_design        newest = held[slot];
            const std::uint32_t also   = random.below(16u);
            if (also < 2u) { // one it holds, of any slot
                const std::size_t other = random.below(static_cast<std::uint32_t>(N));
                if (held[other].count != 0u) {
                    newest = held[other];
                    record.post(s.designs, other, newest);
                }
            }
            else if (also == 2u) {
                newest = table_design{nullptr, 0u, ++stamp};
                record.post(s.designs, Record::elsewhere, newest);
            }
            if (n + 1u == k_designs) {
                s.last.store(newest.stamp, std::memory_order_relaxed);
            }
        }
        return k_designs;
    }

    /// The audio thread's side of a row: a stage, its states, and what it saw.
    template <change Change, std::size_t States, std::size_t N>
    class audio_side {
      public:
        using stage_type = catenae_fixtures::table_reader<Change, k_hop>;

        reading_account account{};           // what its hops read
        std::uint32_t   taken       = 0;     // designs set
        bool            never_ended = false; // the last design was not settled on in k_stall

        explicit audio_side(const table_design& first)
        : m_stage{first} {
            account.last = first.stamp; // so a hop of a posted design is heard
            for (std::size_t i = 0; i < States; ++i) {
                m_stage.reset(m_states[i]);
                m_states[i].count = static_cast<std::uint32_t>(i) * 24u; // out of step
            }
        }

        /// Takes and runs until the last design is settled on, or the control thread has stalled.
        void operator()(shared<N>& s) {
            while (!s.stalled.load(std::memory_order_relaxed)) {
                const std::uint32_t last = s.last.load(std::memory_order_relaxed);
                const bool          set  = take(s.designs);
                taken += set ? 1u : 0u;
                if (last != 0u && (ended_on(last) || too_long())) {
                    return;
                }
                run();
                if (!set) { // so a machine with more to do than cores lets the other side in
                    std::this_thread::yield();
                }
            }
        }

      private:
        bool take(catenae::exchange<table_design>& designs) {
            return catenae_test::on_audio_path([&]() noexcept {
                return std::apply([&](const auto&... st) noexcept { return designs.take_into(m_stage, st...); },
                                  m_states);
            });
        }

        bool ended_on(std::uint32_t last) const {
            bool settled = m_stage.design().stamp == last;
            for (const auto& st : m_states) {
                settled = settled && m_stage.settled(st);
            }
            return settled;
        }

        bool too_long() {
            const auto now = std::chrono::steady_clock::now();
            if (!m_waiting) {
                m_waiting = true;
                m_until   = now + k_stall;
            }
            never_ended = now > m_until;
            return never_ended;
        }

        void run() {
            const std::uint32_t frames = m_random.below(5u) == 0u ? m_random.below(k_hop * 5u / 2u) : k_hop / 4u;
            for (auto& st : m_states) {
                catenae_test::on_audio_path(
                    [&]() noexcept { m_stage.run(st, frames, account, catenae_fixtures::wrong_words); });
            }
        }

        stage_type                                     m_stage;
        std::array<typename stage_type::state, States> m_states{};
        numbers                                        m_random{0x2545F491u};
        std::chrono::steady_clock::time_point          m_until{};
        bool                                           m_waiting = false;
    };

    /// One row: two threads over a stage that changes as `Change` says, with `States` states and
    /// `N` tables, the first design in slot 0 or in none.
    template <change Change, std::size_t States, std::size_t N, typename Record = by_slots<N>>
    void two_threads(bool elsewhere) {
        if (::testing::Test::HasFailure()) {
            return; // a row before it stalled or tore
        }
        auto   s = std::make_unique<shared<N>>();
        Record record{};
        write_table(s->tables[0], 1u);
        write_table(s->constant, 1u);
        audio_side<Change, States, N> side{table_design{elsewhere ? s->constant : s->tables[0], k_table, 1u}};
        record.first(s->designs, elsewhere ? Record::elsewhere : 0u); // before the audio thread runs
        std::thread         audio([&] { side(*s); });
        const std::uint32_t posted = control(*s, record);
        audio.join();
        EXPECT_EQ(posted, k_designs) << "no table came back in " << k_stall.count() << " s";
        EXPECT_FALSE(side.never_ended) << "the last design was not settled on in " << k_stall.count() << " s";
        EXPECT_EQ(side.account.wrong, 0u) << "of " << side.account.tables << " tables read";
        // Both went on: a table is written again only once a design posted after it was taken, so
        // at most N tables are written before the first is taken, and N more for each: all of them
        // where the design taken views none.
        EXPECT_GE(side.taken * N + N, k_designs);
        EXPECT_GT(side.account.heard, 0u);
    }

    // @relation(CAT-EXCHANGE-002, CAT-EXCHANGE-003, CAT-EXCHANGE-004, scope=function)
    TEST(exchange_threads, AStageThatSteps) {
        two_threads<change::steps, 1, 2>(false);
        two_threads<change::steps, 1, 2>(true);
        two_threads<change::steps, 2, 3>(false);
    }

    // @relation(CAT-EXCHANGE-002, CAT-EXCHANGE-003, CAT-EXCHANGE-004, scope=function)
    TEST(exchange_threads, AStageThatFades) {
        two_threads<change::fades, 1, 2>(false);
        two_threads<change::fades, 1, 2>(true);
        two_threads<change::fades, 1, 3>(false);
    }

    // @relation(CAT-EXCHANGE-002, CAT-EXCHANGE-003, CAT-EXCHANGE-004, scope=function)
    TEST(exchange_threads, TwoStatesOfAStageThatFades) {
        two_threads<change::fades, 2, 2>(false);
        two_threads<change::fades, 2, 3>(false);
    }

    // @relation(CAT-EXCHANGE-002, CAT-EXCHANGE-004, scope=function)
    TEST(exchange_threads, AHostWithItsOwnRecord) {
        two_threads<change::steps, 1, 2, by_generations<2>>(false);
        two_threads<change::fades, 1, 2, by_generations<2>>(false);
        two_threads<change::fades, 2, 3, by_generations<3>>(true);
    }

    // --- An FFT FIR's spectra through an exchange ------------------------------------------------

    constexpr std::size_t   k_taps      = 33;
    constexpr std::uint32_t k_responses = 7;
    constexpr std::size_t   k_callback  = 48;

    constexpr catenae::stage_latency k_latency{0.0f, 0.0f};

    using convolver     = catenae::fft_fir_any<float, 2, k_taps, k_hop>;
    using filter_design = convolver::design_type;
    using spectrum      = filter_design::table_type;

    /// Response `id`'s design over `table`, which it writes.
    filter_design response(std::uint32_t id, spectrum& table) {
        std::array<float, k_taps> taps{};
        numbers                   random{0x1234567u + id};
        for (float& tap : taps) {
            tap = static_cast<float>(random.below(2001u)) * 1e-3f - 1.0f;
        }
        std::array<catenae::complex<double>, filter_design::workspace_size> workspace{};
        const auto                                                          made =
            filter_design::from_taps(filter_design::taps_type::from_table(taps, k_latency), table, workspace);
        EXPECT_TRUE(static_cast<bool>(made));
        return *made;
    }

    /// The values of a call's output: all a bare one may give, and a steady one's count exactly.
    template <typename Stage>
    constexpr std::size_t room_for() {
        return 2u * (catenae::stage_traits<Stage>::is_frame_synchronous ? k_callback : k_callback + k_hop);
    }

    /// What the two threads hold of an FFT FIR's row. Which response a table holds is written before
    /// its post, so the exchange carries that too.
    struct spectra {
        catenae::exchange<filter_design>  designs;
        std::array<spectrum, 2>           tables;
        std::array<std::uint32_t, 2>      id;
        std::array<spectrum, k_responses> constant; // each response in a table nobody writes
        std::atomic<bool>                 done{false};
    };

    /// The audio thread's side: two streams through one stage, and beside it the same stage given
    /// the same responses out of the tables nobody writes.
    template <typename Stage>
    class two_streams {
      public:
        std::uint32_t taken  = 0; // designs set
        std::uint32_t differ = 0; // outputs that were not the other stage's
        std::uint32_t unlike = 0; // and counts

        two_streams(spectra& s, const filter_design& first)
        : m_s{s}
        , m_stage{convolver{first}}
        , m_beside{convolver{filter_design::from_table(s.constant[0], k_latency)}} {
            for (std::size_t i = 0; i < 2; ++i) {
                catenae::stage_traits<Stage>::reset(m_stage, m_served_state[i]);
                catenae::stage_traits<Stage>::reset(m_beside, m_beside_state[i]);
            }
        }

        void operator()() {
            for (;;) {
                const bool last = m_s.done.load(std::memory_order_acquire);
                const bool set  = take();
                stream(0);
                stream(1);
                if (last && !set) {
                    return;
                }
                if (!set) {
                    std::this_thread::yield();
                }
            }
        }

      private:
        bool take() {
            const bool set = catenae_test::on_audio_path(
                [&]() noexcept { return m_s.designs.take_into(m_stage, m_served_state[0], m_served_state[1]); });
            if (set) {
                const std::size_t slot = m_stage.design().table().data() == m_s.tables[1].data() ? 1u : 0u;
                m_beside.set_design(filter_design::from_table(m_s.constant[m_s.id[slot]], k_latency));
                ++taken;
            }
            return set;
        }

        void stream(std::size_t i) {
            std::array<float, 2 * k_callback>           in{};
            std::array<float, 2 * (k_callback + k_hop)> out{};
            std::array<float, 2 * (k_callback + k_hop)> want{};
            for (float& x : in) {
                x = static_cast<float>(m_random.below(2001u)) * 1e-3f - 1.0f;
            }
            const catenae::span<const float> input{in};
            const std::size_t                n = catenae_test::on_audio_path([&]() noexcept {
                return static_cast<std::size_t>(m_stage.run(m_served_state[i], m_workspace, input,
                                                                           catenae::span<float>{out.data(), room_for<Stage>()}));
            });
            const std::size_t                m = m_beside.run(m_beside_state[i], m_workspace, input,
                                                              catenae::span<float>{want.data(), room_for<Stage>()});
            unlike += n != m ? 1u : 0u;
            differ += std::memcmp(out.data(), want.data(), sizeof(out)) != 0 ? 1u : 0u;
        }

        spectra&                  m_s;
        Stage                     m_stage;
        Stage                     m_beside;
        typename Stage::state     m_served_state[2]{};
        typename Stage::state     m_beside_state[2]{};
        typename Stage::workspace m_workspace{};
        numbers                   m_random{0x2545F491u};
    };

    /// A control thread writes and posts the spectra of a stage that two streams run through: the
    /// same bits as from tables nobody writes.
    template <typename Stage>
    void serves_between_two_threads() {
        auto s = std::make_unique<spectra>();
        for (std::uint32_t id = 0; id < k_responses; ++id) {
            static_cast<void>(response(id, s->constant[id]));
        }
        catenae::exchange_slots<2> slots;
        auto                       side = std::make_unique<two_streams<Stage>>(*s, response(0, s->tables[0]));
        std::thread                audio([&] { (*side)(); });
        std::uint32_t              posted = 0;
        constexpr std::uint32_t    k_each = k_designs / 2u;
        for (; posted < k_each; ++posted) {
            const std::size_t slot = wait_for_slot(2, [&] { return slots.writable_slot(s->designs); });
            if (slot == 2u) {
                break;
            }
            const std::uint32_t id = (posted + 1u) % k_responses;
            s->id[slot]            = id;
            slots.post(s->designs, slot, response(id, s->tables[slot]));
        }
        s->done.store(true, std::memory_order_release);
        audio.join();
        EXPECT_EQ(posted, k_each) << "no table came back in " << k_stall.count() << " s";
        EXPECT_EQ(side->differ, 0u);
        EXPECT_EQ(side->unlike, 0u);
        EXPECT_EQ(side->taken, k_each); // of two tables, one comes back only once the other's was taken
    }

    // @relation(CAT-FFT-FIR-008, CAT-EXCHANGE-004, scope=function)
    TEST(exchange_threads, AnFftFirsSpectra) {
        serves_between_two_threads<convolver>();
    }

    // @relation(CAT-STEADY-009, CAT-EXCHANGE-004, scope=function)
    TEST(exchange_threads, AnFftFirsSpectraInSteady) {
        serves_between_two_threads<catenae::steady<convolver>>();
    }

} // namespace

#endif // CATENAE_TEST_THREADS
