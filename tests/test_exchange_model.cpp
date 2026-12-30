/// @file test_exchange_model.cpp
/// @brief Every interleaving of an exchange's two sides, over the code itself (include/catenae/exchange.h).
//
// Copyright 2026 Timothy Place
//
// A search, breadth first: a node is a real exchange, its slots and a real stage with its states,
// and a step runs one of their calls. Where a search closes, every reachable state was visited.
//
// The control thread's steps: ask `writable_slot()` for a slot; write that slot's table; post a
// design of it; post again a design it holds, of any slot whose table it has not written since;
// post a design that views no slot. The audio thread's: the three pieces of `take_into()`, each a
// step, and a run of one frame a state, or of none, or of five, a hop being two frames; and it may
// reset its states between callbacks. A step is one operation of a triple buffer at most, an
// operation swapping one word once, and a take's load ahead of its swap finding a design or none and
// as good as made at the swap; but for `writable_slot()`, which looks for a notice once a slot. A
// notice that lands between two of its looks may free a slot already refused, so from each ask the
// search goes on as if any slot then free had been given, and as if none had. What happens inside
// one, and the memory orders, are test_mailbox.cpp's and test_exchange_threads.cpp's.
//
// What is asked of every state:
//   stale   no design that waits, that the stage holds or that a state may read views a table
//           written since the design was posted; and no state that says it has settled holds the
//           stage's view with another response in it, which would be a fade not made;
//   lost    left alone, the audio thread comes to hold the design posted last;
//   stuck   and the control thread is then given a slot.
//
// The key of a state is what it means and not its bytes: each design as its slot and whether its
// table is as it was, and generations by their order alone, since nothing asks more of them than
// which is later. So a search closes over any number of posts.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <memory>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/exchange.h"
#include "catenae_fixtures/table_reader.h"
#include "exchange_support.h"

namespace {

    using catenae::detail::exchange_seam;
    using catenae_fixtures::change;
    using catenae_fixtures::same_view;
    using catenae_fixtures::table_design;

    constexpr std::size_t   k_most_slots = 4;
    const std::uint32_t     k_words[k_most_slots + 1]{}; // a slot's address; the last is no slot's
    constexpr std::uint32_t k_hop  = 2;
    constexpr std::uint8_t  k_idle = 0xFF;

    struct rules {
        bool first_elsewhere = false; // the design the stage was made with views no slot
        bool again           = true;  // the host posts a design it holds again
        bool nothing         = true;  // and designs that view no slot
        bool resets          = false; // and stops, resets the exchange, and starts
        // What a host must not do (AOU-028 to AOU-031):
        bool names_one    = false; // two states run, one is named
        bool around       = false; // a held design is posted by the exchange's own post()
        bool resets_early = false; // the reset is made whether or not the states have settled
        bool on_a_copy    = false; // take_into() is given one copy of the stage that runs, kept
    };

    /// Everything both threads hold. Copied by its bytes: the buffers' atomic words are plain
    /// words where one thread runs.
    template <change Change, std::size_t States, std::size_t N>
    struct world {
        using stage_type = catenae_fixtures::table_reader<Change, k_hop>;

        catenae::exchange<table_design> designs;
        catenae::exchange_slots<N>      slots;
        stage_type                      stage{table_design{nullptr, 0u, 0u}};
        stage_type                      copy{table_design{nullptr, 0u, 0u}};
        typename stage_type::state      states[States]{};
        std::uint32_t                   table[N]{};  // the response each table holds now
        bool                            ever[N]{};   // whether a design of it was ever posted
        std::uint32_t                   responses{}; // the last response written
        table_design                    newest{};    // posted last
        std::uint8_t                    slot{};      // the slot asked for, or idle
        bool                            written{};   // and whether it is written
        std::uint8_t                    at{};        // the audio thread's next piece
    };

    template <typename World>
    std::unique_ptr<World> copy_of(const World& w) {
        auto to = std::make_unique<World>();
        std::memcpy(static_cast<void*>(to.get()), static_cast<const void*>(&w), sizeof(World));
        return to;
    }

    std::size_t slot_of(const table_design& d) {
        return d.words == nullptr ? k_most_slots + 1 : static_cast<std::size_t>(d.words - k_words);
    }

    /// What a search found: the steps to the first state gone wrong, -1 for never.
    struct found_t {
        std::size_t states = 0;
        bool        closed = false;
        int         stale  = -1;
        int         lost   = -1;
        int         stuck  = -1;
        int         unlike = -1; // take_into() is not its three pieces
        std::string path;        // the steps to the first of stale, lost and stuck

        bool wrong() const {
            return stale >= 0 || lost >= 0 || stuck >= 0;
        }
    };

    template <change Change, std::size_t States, std::size_t N>
    class search {
        using world_type = world<Change, States, N>;

      public:
        explicit search(const rules& r)
        : m_rules(r) {}

        /// Until every reachable state is visited, one is wrong, or `most` are seen.
        found_t run(std::size_t most) {
            world_type first;
            start(first);
            visit(first, 0, 0, "");
            while (!m_open.empty() && !m_found.wrong() && m_seen.size() <= most) {
                const auto [w, id] = std::move(m_open.front());
                m_open.pop_front();
                control(*w, id, m_nodes[id].depth + 1);
                audio(*w, id, m_nodes[id].depth + 1);
            }
            m_found.closed = m_open.empty();
            m_found.states = m_seen.size();
            return m_found;
        }

      private:
        struct node {
            std::size_t from;
            int         depth;
            const char* by;
        };

        void start(world_type& w) const {
            const table_design d{m_rules.first_elsewhere ? k_words + k_most_slots : k_words, 1u, 0u};
            if (m_rules.first_elsewhere) {
                w.slots.reset(w.designs, w.slots.elsewhere);
            }
            else {
                w.ever[0] = true;
            }
            w.stage.set_design(d);
            w.copy.set_design(d);
            w.newest            = d;
            w.slot              = k_idle;
            std::uint32_t place = 0;
            for (auto& s : w.states) {
                w.stage.reset(s);
                s.count = place++ % k_hop; // out of step
            }
        }

        /// `call` with the stage the host names, and the states it names.
        template <typename Call>
        auto named(world_type& w, Call&& call) const {
            auto& stage = m_rules.on_a_copy ? w.copy : w.stage;
            if constexpr (States == 1) {
                return call(stage, w.states[0]);
            }
            else {
                return m_rules.names_one ? call(stage, w.states[0]) : call(stage, w.states[0], w.states[1]);
            }
        }

        static bool as_it_was(const world_type& w, const table_design& d) {
            const std::size_t slot = slot_of(d);
            return slot >= N || w.table[slot] == d.stamp;
        }

        /// Whether a design the audio thread has, or will be given, views a table written since.
        static bool stale(const world_type& w) {
            bool good = as_it_was(w, w.stage.design());
            for (const auto& s : w.states) {
                if (Change == change::fades) {
                    good = good && (w.stage.settled(s) ? s.from.stamp == w.stage.design().stamp : as_it_was(w, s.from));
                }
            }
            auto look = copy_of(w);
            exchange_seam::waiting_design(
                look->designs, [&](const table_design& d, std::uint64_t) { good = good && as_it_was(w, d); });
            return !good;
        }

        /// The audio thread's next piece, on `w`; whether each table it read was its design's.
        bool piece(world_type& w, std::uint32_t frames = 1u) const {
            if (w.at == 0u || w.at == 2u) {
                named(w, [&](const auto& stage, const auto&... s) { exchange_seam::ask(w.designs, stage, s...); });
                ++w.at;
                return true;
            }
            if (w.at == 1u) {
                w.at = exchange_seam::set(w.designs, m_rules.on_a_copy ? w.copy : w.stage) ? 2u : 3u;
                return true;
            }
            catenae_fixtures::reading_account account{};
            for (auto& s : w.states) {
                w.stage.run(s, frames, account, [&](const table_design& d) { return as_it_was(w, d) ? 0u : 1u; });
            }
            w.at = 0u;
            return account.wrong == 0u;
        }

        void check(world_type& w, int depth) {
            if (stale(w)) {
                m_found.stale = depth;
            }
            if (w.at == 0u) { // the public call and its pieces: one state
                auto whole = copy_of(w);
                auto parts = copy_of(w);
                named(*whole, [&](auto& stage, const auto&... s) { whole->designs.take_into(stage, s...); });
                do {
                    piece(*parts);
                } while (parts->at != 3u);
                parts->at = 0u;
                if (key_of(*whole) != key_of(*parts)) {
                    m_found.unlike = depth;
                }
            }
            // Left alone: the table asked for is written and posted, and the audio thread runs on.
            auto on = copy_of(w);
            if (on->slot != k_idle) {
                write(*on);
                post(*on, on->slot);
            }
            for (std::uint32_t p = 0; p < 4u * 4u * k_hop; ++p) {
                piece(*on);
            }
            const table_design& held = (m_rules.on_a_copy ? on->copy : on->stage).design();
            if (!same_view(held, on->newest) || held.stamp != on->newest.stamp) {
                m_found.lost = depth;
            }
            if (on->slots.writable_slot(on->designs) == on->slots.none) {
                m_found.stuck = depth;
            }
        }

        static void write(world_type& w) {
            if (!w.written) {
                w.table[w.slot] = ++w.responses;
                w.written       = true;
            }
        }

        static void post(world_type& w, std::size_t slot) {
            table_design d{nullptr, 0u, 0u};
            if (slot < N) {
                d            = table_design{k_words + slot, 1u, w.table[slot]};
                w.ever[slot] = true;
            }
            w.slots.post(w.designs, slot < N ? slot : w.slots.elsewhere, d);
            w.newest = d;
            if (slot == w.slot) {
                w.slot    = k_idle;
                w.written = false;
            }
        }

        /// The control thread asks, in `next`, for a slot: what it is given, and what it may be.
        void ask(world_type& next, std::size_t id, int depth) {
            const std::size_t slot = next.slots.writable_slot(next.designs);
            if (slot == next.slots.none) {
                visit(next, id, depth, "ask, given none");
                return;
            }
            next.slot = static_cast<std::uint8_t>(slot);
            for (std::size_t other = 0; other < N; ++other) {
                if (other != slot && exchange_seam::free(next.designs, next.slots, other)) {
                    auto t  = copy_of(next);
                    t->slot = static_cast<std::uint8_t>(other);
                    visit(*t, id, depth, "ask, given another");
                }
            }
            auto t  = copy_of(next);
            t->slot = k_idle;
            visit(*t, id, depth, "ask, refused by an older notice");
            visit(next, id, depth, "ask, given one");
        }

        /// Each step the control thread may take from `w`.
        void control(const world_type& w, std::size_t id, int depth) {
            auto next = copy_of(w);
            if (w.slot == k_idle) {
                ask(*next, id, depth);
            }
            else if (!w.written) {
                write(*next);
                visit(*next, id, depth, "write");
            }
            else {
                post(*next, w.slot);
                visit(*next, id, depth, "post");
            }
            for (std::size_t s = 0; m_rules.again && s < N; ++s) {
                if (w.ever[s] && w.slot != s) {
                    auto t = copy_of(w);
                    if (m_rules.around) {
                        t->newest = table_design{k_words + s, 1u, t->table[s]};
                        t->designs.post(t->newest);
                    }
                    else {
                        post(*t, s);
                    }
                    visit(*t, id, depth, "post one held");
                }
            }
            if (m_rules.nothing) {
                auto t = copy_of(w);
                post(*t, N);
                visit(*t, id, depth, "post none");
            }
        }

        /// The two resets, with neither side running.
        void resets(const world_type& w, std::size_t id, int depth) {
            auto t = copy_of(w);
            for (auto& s : t->states) {
                t->stage.reset(s);
            }
            visit(*t, id, depth, "reset the states");
            bool settled = true;
            for (const auto& s : w.states) {
                settled = settled && w.stage.settled(s);
            }
            if (settled || m_rules.resets_early) {
                auto              still = copy_of(w);
                const std::size_t slot  = slot_of(still->stage.design());
                still->slots.reset(still->designs, slot < N ? slot : still->slots.elsewhere);
                still->newest = still->stage.design();
                visit(*still, id, depth, "reset");
            }
        }

        /// Each the audio thread may take, and the resets.
        void audio(const world_type& w, std::size_t id, int depth) {
            static constexpr const char* names[4] = {"settled?", "take", "settled now?", "run"};
            for (const std::uint32_t frames : {1u, 0u, 5u}) {
                if (frames == 1u || w.at == 3u) {
                    auto t = copy_of(w);
                    if (!piece(*t, frames)) {
                        m_found.stale = depth;
                    }
                    visit(*t, id, depth, frames == 0u ? "run none" : (frames == 5u ? "run five" : names[w.at]));
                }
            }
            if (m_rules.resets && w.at == 0u) {
                resets(w, id, depth);
            }
        }

        void visit(world_type& w, std::size_t from, int depth, const char* by) {
            if (!m_seen.insert(key_of(w)).second) {
                return;
            }
            m_nodes.push_back(node{from, depth, by});
            const bool was = m_found.wrong();
            check(w, depth);
            if (!was && m_found.wrong()) {
                for (std::size_t n = m_nodes.size() - 1; n != 0; n = m_nodes[n].from) {
                    m_found.path = std::string(m_nodes[n].by) + (m_found.path.empty() ? "" : ", ") + m_found.path;
                }
            }
            m_open.emplace_back(copy_of(w), m_nodes.size() - 1);
        }

        static std::string key_of(const world_type& w) {
            std::vector<std::uint64_t> counts; // every generation held, in one order
            const auto                 count = [&](std::uint64_t g) { counts.push_back(g); };
            std::string                key;
            const auto                 view = [&](const table_design& d) {
                key.push_back(static_cast<char>(slot_of(d)));
                key.push_back(as_it_was(w, d) ? '1' : '0');
            };
            exchange_seam::counts(w.designs, count);
            exchange_seam::counts(w.slots, count);
            auto look = copy_of(w);
            key.push_back(exchange_seam::waiting_design(look->designs,
                                                        [&](const table_design& d, std::uint64_t g) {
                                                            view(d);
                                                            count(g);
                                                        })
                              ? 'd'
                              : '-');
            key.push_back(exchange_seam::waiting_notice(look->designs, count) ? 'n' : '-');
            view(w.stage.design());
            view(w.newest);
            for (const auto& s : w.states) {
                key.push_back(static_cast<char>(s.count));
                if (Change == change::fades) {
                    view(s.from);
                }
            }
            for (const bool e : w.ever) {
                key.push_back(e ? '1' : '0');
            }
            key.push_back(static_cast<char>(w.slot));
            key.push_back(w.written ? '1' : '0');
            key.push_back(static_cast<char>(w.at));
            key.push_back(static_cast<char>(exchange_seam::first(w.slots)));
            std::vector<std::uint64_t> order = counts;
            order.push_back(0u);
            std::sort(order.begin(), order.end());
            order.erase(std::unique(order.begin(), order.end()), order.end());
            for (const std::uint64_t g : counts) {
                key.push_back(static_cast<char>(std::lower_bound(order.begin(), order.end(), g) - order.begin()));
            }
            return key;
        }

        rules                                                           m_rules;
        found_t                                                         m_found;
        std::unordered_set<std::string>                                 m_seen;
        std::vector<node>                                               m_nodes;
        std::deque<std::pair<std::unique_ptr<world_type>, std::size_t>> m_open;
    };

    constexpr std::size_t k_most_states = 2000000; // a search stopped here has not closed

    /// Every reachable state visited, and nothing stale, lost or stuck in any.
    template <change Change, std::size_t States, std::size_t N>
    void closes(rules r) {
        for (const bool elsewhere : {false, true}) {
            r.first_elsewhere   = elsewhere;
            const found_t found = search<Change, States, N>(r).run(k_most_states);
            EXPECT_TRUE(found.closed) << found.states << " states";
            EXPECT_FALSE(found.wrong()) << "stale " << found.stale << ", lost " << found.lost << ", stuck "
                                        << found.stuck << ": " << found.path;
            EXPECT_EQ(found.unlike, -1) << "take_into() is not its three pieces";
            std::printf("[ states ] %lu, the first design %s\n", static_cast<unsigned long>(found.states),
                        elsewhere ? "elsewhere" : "in slot 0");
        }
    }

    /// The first state gone wrong, for a host that does what it must not.
    template <change Change, std::size_t States>
    found_t goes_wrong(const rules& r) {
        const found_t found = search<Change, States, 2>(r).run(k_most_states);
        EXPECT_TRUE(found.wrong()) << found.states << " states, none wrong";
        return found;
    }

    /// A fresh table for every design, and no reset.
    constexpr rules fresh_tables() {
        rules r;
        r.again   = false;
        r.nothing = false;
        return r;
    }

#if !defined(CATENAE_TEST_EMULATED)
    /// Designs held and posted again, designs of no slot, and resets.
    constexpr rules everything() {
        rules r;
        r.resets = true;
        return r;
    }
#endif

    // @relation(CAT-EXCHANGE-002, CAT-EXCHANGE-003, CAT-EXCHANGE-007, CAT-EXCHANGE-009, scope=function)
    TEST(exchange_model, TwoTablesAFreshOneADesign) {
        closes<change::steps, 1, 2>(fresh_tables());
        closes<change::steps, 2, 2>(fresh_tables());
        closes<change::fades, 1, 2>(fresh_tables());
        closes<change::fades, 2, 2>(fresh_tables());
    }

    // @relation(CAT-EXCHANGE-002, CAT-EXCHANGE-007, CAT-EXCHANGE-009, scope=function)
    TEST(exchange_model, ThreeTablesAFreshOneADesign) {
        closes<change::steps, 2, 3>(fresh_tables());
        closes<change::fades, 1, 3>(fresh_tables());
        closes<change::fades, 2, 3>(fresh_tables());
    }

#if !defined(CATENAE_TEST_EMULATED)
    // From here to the #endif, up to 591,984 states: more than the smallest board's 2 MB hold.
    // @relation(CAT-EXCHANGE-002, CAT-EXCHANGE-007, CAT-EXCHANGE-009, scope=function)
    TEST(exchange_model, FourTablesAFreshOneADesign) {
        closes<change::steps, 1, 4>(fresh_tables());
        closes<change::fades, 1, 4>(fresh_tables());
    }

    // @relation(CAT-EXCHANGE-002, CAT-EXCHANGE-007, CAT-EXCHANGE-009, CAT-EXCHANGE-010, scope=function)
    TEST(exchange_model, TwoTablesOneState) {
        closes<change::steps, 1, 2>(everything());
        closes<change::fades, 1, 2>(everything());
    }

    // @relation(CAT-EXCHANGE-002, CAT-EXCHANGE-007, CAT-EXCHANGE-009, CAT-EXCHANGE-010, scope=function)
    TEST(exchange_model, TwoTablesTwoStates) {
        closes<change::steps, 2, 2>(everything());
        closes<change::fades, 2, 2>(everything());
    }

    // @relation(CAT-EXCHANGE-002, CAT-EXCHANGE-007, CAT-EXCHANGE-009, CAT-EXCHANGE-010, scope=function)
    TEST(exchange_model, ThreeTablesOneState) {
        closes<change::steps, 1, 3>(everything());
        closes<change::fades, 1, 3>(everything());
    }
#endif

    // A state that runs and is not named, one copy of the stage named in every call, a held design posted
    // past the slots, and a reset before a fade is out: a table read after it was written, or none given
    // back.
    // @relation(CAT-EXCHANGE-013, scope=function)
    TEST(exchange_model, WhatItCannotSeeGoesWrong) {
        rules r     = fresh_tables();
        r.names_one = true;
        EXPECT_GE((goes_wrong<change::fades, 2>(r).stale), 0);
        r.names_one = false;
        r.on_a_copy = true;
        EXPECT_GE((goes_wrong<change::steps, 1>(r).stale), 0);
        EXPECT_GE((goes_wrong<change::fades, 1>(r).stuck), 0); // it never settles: no table comes back
        r.on_a_copy = false;
        r.again     = true;
        r.around    = true;
        EXPECT_GE((goes_wrong<change::steps, 1>(r).stale), 0);
        EXPECT_GE((goes_wrong<change::fades, 1>(r).stale), 0);
        r              = fresh_tables();
        r.resets       = true;
        r.resets_early = true;
        EXPECT_GE((goes_wrong<change::fades, 1>(r).stale), 0);
    }

    // Where the stage steps no state holds a design, so a state not named and a reset at any time
    // harm nothing.
    // @relation(CAT-EXCHANGE-013, scope=function)
    TEST(exchange_model, AStageThatStepsIsHarmedByNeither) {
        rules r     = fresh_tables();
        r.names_one = true;
        closes<change::steps, 2, 2>(r);
        r              = fresh_tables();
        r.resets       = true;
        r.resets_early = true;
        closes<change::steps, 1, 2>(r);
    }

} // namespace
