// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/exchange4): every interleaving of the two sides, breadth
// first, over the code itself: a node of the search is the bytes of a real exchange, real slots and
// a real stage and its states, and a step runs one of their calls. Where the search closes, every
// reachable state was visited.
//
// The control thread's steps: ask writable_slot() for a slot; write that slot's table; post a
// design of it; post again a design it holds, of any slot whose table it has not written since;
// post a design that views no slot. The audio thread's: the three pieces of take_into(), each a
// step, and a run of one frame a state, or of none, or of five, hops being two frames; and it may
// reset its states between callbacks. A step is one operation of a triple buffer at most. What
// happens inside one, and the memory orders, are the mailbox's own battery's and threads4's. Every
// operation of the buffer is one exchange of one word, but take()'s load ahead of its own, which
// finds a design or none and is as good as made at the exchange.
//
// What is asked of every state:
//   stale   no design that waits, that the stage holds, or that a state may read views a table
//           written since the design was posted; and no state that says it has settled holds the
//           stage's view with another response in it, which would be a fade not made;
//   lost    left alone, the audio thread comes to hold the design posted last;
//   stuck   and the control thread is then given a slot.
//
// The key of a state is what it means and not its bytes: each design as its slot and whether its
// table is as it was, and generations by their order alone where the count never wraps (nothing
// asks more of them than which is later), so the search closes over any number of posts. Left out:
// which of a buffer's three slots is whose, the three being alike, and a state's designs that its
// rule never reads.
//
//   model4            every section; model4 N, one

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <memory>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

#include "exchange4.h"
#include "fixture4.h"
#include "seam4.h"

namespace {

    using fixture4::design;
    using fixture4::take_up;
    using sketch4::counted;
    using sketch4::seam;
    using sketch4::serial;

    int         g_fails = 0;
    std::size_t g_most  = 3000000; // states a row may reach, 3 GB of them at the worst

    constexpr std::size_t   k_most_slots = 4;
    const std::uint32_t     k_words[k_most_slots + 1]{}; // a slot's address; the last a constant's
    constexpr std::uint32_t k_hop  = 2;
    constexpr std::uint8_t  k_idle = 0xFF;

    struct rules {
        bool first_elsewhere = false; // the design the stage was made with views no slot
        bool again           = true;  // the host posts a design it holds again
        bool nothing         = true;  // and designs that view no slot
        bool resets          = false; // and stops, resets the exchange, and starts
        bool to_stale        = false; // the search does not end at a control thread left waiting
        // What a host must not do:
        bool names_one    = false; // two states run, one is named
        bool around       = false; // a held design is posted by the exchange's own post()
        bool resets_early = false; // the reset is made whether or not the states have settled
        bool on_a_copy    = false; // take_into() is given a copy of the stage that runs
    };

    /// Everything both threads hold. Copied by its bytes: the buffers' atomic words are plain
    /// words where one thread runs.
    template <take_up Rule, std::size_t States, std::size_t N, typename Count>
    struct world {
        using stage_type = fixture4::stage<Rule, k_hop>;

        sketch4::exchange<design, Count>  designs;
        sketch4::exchange_slots<N, Count> slots;
        stage_type                        stage{design{nullptr, 0u, 0u}};
        stage_type                        copy{design{nullptr, 0u, 0u}};
        typename stage_type::state        states[States];
        std::uint32_t                     table[N];  // the response each table holds now
        std::uint32_t                     ever[N];   // whether a design of it was ever posted
        std::uint32_t                     responses; // the last response written
        design                            newest;    // posted last
        std::uint8_t                      slot;      // the slot asked for, or idle
        std::uint8_t                      written;   // and whether it is written
        std::uint8_t                      at;        // the audio thread's next piece
        std::uint8_t                      pad[5];
    };

    template <typename World>
    std::unique_ptr<World> copy_of(const World& w) {
        auto to = std::make_unique<World>();
        std::memcpy(static_cast<void*>(to.get()), static_cast<const void*>(&w), sizeof(World));
        return to;
    }

    std::size_t slot_of(const design& d) {
        return d.words == nullptr ? k_most_slots + 1 : static_cast<std::size_t>(d.words - k_words);
    }

    template <take_up Rule, std::size_t States, std::size_t N, typename Count>
    class search {
        using world_type = world<Rule, States, N, Count>;

      public:
        explicit search(const rules& r)
        : m_rules(r) {}

        struct result {
            std::size_t states   = 0;
            bool        closed   = false;
            int         stale    = -1; // the steps to the first, or never
            int         lost     = -1;
            int         stuck    = -1;
            int         unlike   = -1; // take_into() is not its three pieces
            int         replaced = -1; // a post over a design never taken
            std::string path;
        };

        result run(std::size_t most) {
            result     found;
            world_type first;
            std::memset(static_cast<void*>(&first), 0, sizeof first);
            start(first);
            visit(first, 0, 0, "", found);
            while (!m_open.empty() && found.stale < 0 && (m_rules.to_stale || !wrong(found))) {
                if (m_seen.size() > most) {
                    found.states = m_seen.size();
                    return found;
                }
                const auto [w, id] = std::move(m_open.front());
                m_open.pop_front();
                const int depth = m_nodes[id].depth + 1;
                step(*w, id, depth, found);
            }
            found.closed = m_open.empty();
            found.states = m_seen.size();
            return found;
        }

      private:
        struct node {
            std::size_t from;
            int         depth;
            std::string by;
        };

        void start(world_type& w) {
            const design d = m_rules.first_elsewhere ? design{k_words + k_most_slots, 1u, 0u}
                                                     : design{k_words, 1u, 0u};
            if constexpr (!std::is_same<Count, counted>::value) {
                seam::start_at(w.designs, typename Count::type{0});
            }
            if (m_rules.first_elsewhere) {
                w.slots.reset(w.designs, w.slots.elsewhere);
            }
            else {
                w.ever[0] = 1u;
            }
            w.stage.set_design(d);
            w.copy.set_design(d);
            w.newest = d;
            w.slot   = k_idle;
            for (std::size_t s = 0; s < States; ++s) {
                w.stage.reset(w.states[s]);
                w.states[s].count = static_cast<std::uint32_t>(s % k_hop); // out of step
            }
        }

        template <typename Call>
        static void for_states(world_type& w, Call&& call) {
            if constexpr (States == 1) {
                call(w.states[0]);
            }
            else {
                call(w.states[0], w.states[1]);
            }
        }

        void ask(world_type& w) const {
            auto& stage = m_rules.on_a_copy ? w.copy : w.stage;
            if (m_rules.names_one) {
                seam::ask(w.designs, stage, w.states[0]);
            }
            else {
                for_states(w, [&](const auto&... s) { seam::ask(w.designs, stage, s...); });
            }
        }

        void whole(world_type& w) const {
            auto& stage = m_rules.on_a_copy ? w.copy : w.stage;
            if (m_rules.names_one) {
                w.designs.take_into(stage, w.states[0]);
            }
            else {
                for_states(w, [&](const auto&... s) { w.designs.take_into(stage, s...); });
            }
        }

        static bool as_it_was(const world_type& w, const design& d) {
            const std::size_t slot = slot_of(d);
            return slot >= N || w.table[slot] == d.stamp;
        }

        /// Whether a design the audio thread has, or will be given, views a table written since.
        static bool stale(const world_type& w) {
            bool good = as_it_was(w, w.stage.design_of());
            for (const auto& s : w.states) {
                if (Rule != take_up::steps && !w.stage.settled(s)) {
                    const bool first =
                        Rule == take_up::steps_at_first || Rule == take_up::fades_at_first;
                    good = good && (Rule == take_up::steps_at_first || as_it_was(w, s.from));
                    good = good && (!first || s.count == 0u || as_it_was(w, s.to));
                }
                if (Rule == take_up::fades && w.stage.settled(s)) {
                    good = good && s.from.stamp == w.stage.design_of().stamp;
                }
            }
            auto look = copy_of(w);
            seam::waiting_design(look->designs,
                                 [&](const design& d, auto) { good = good && as_it_was(w, d); });
            return !good;
        }

        static void run_states(world_type& w, std::uint32_t frames, fixture4::heard& h) {
            for (auto& s : w.states) {
                w.stage.run(s, frames, h, [&](const design& d) {
                    return as_it_was(w, d) ? std::uint64_t{0} : std::uint64_t{1};
                });
            }
        }

        /// The audio thread's next piece, on `w`.
        bool audio(world_type& w, std::uint32_t frames = 1u) const {
            bool read = true;
            if (w.at == 0u || w.at == 2u) {
                ask(w);
                ++w.at;
            }
            else if (w.at == 1u) {
                w.at = seam::set(w.designs, m_rules.on_a_copy ? w.copy : w.stage) ? 2u : 3u;
            }
            else {
                fixture4::heard h{};
                run_states(w, frames, h);
                read = h.wrong == 0u;
                w.at = 0u;
            }
            return read;
        }

        void check(world_type& w, int depth, result& found) const {
            if (found.stale < 0 && stale(w)) {
                found.stale = depth;
            }
            if (w.at == 0u) {
                auto a = copy_of(w);
                auto b = copy_of(w);
                whole(*a);
                do {
                    audio(*b);
                } while (b->at != 3u);
                b->at = 0u;
                if (std::memcmp(static_cast<const void*>(a.get()),
                                static_cast<const void*>(b.get()), sizeof(world_type))
                    != 0) {
                    found.unlike = depth;
                }
            }
            // Left alone: the table asked for is written and posted, and the audio thread runs on.
            auto on = copy_of(w);
            if (on->slot != k_idle) {
                write(*on);
                post(*on, on->slot, nullptr);
            }
            for (std::uint32_t piece = 0; piece < 4u * 4u * k_hop; ++piece) {
                audio(*on);
            }
            const design& held = (m_rules.on_a_copy ? on->copy : on->stage).design_of();
            if (found.lost < 0
                && !(same_view(held, on->newest) && held.stamp == on->newest.stamp)) {
                found.lost = depth;
            }
            if (found.stuck < 0 && on->slots.writable_slot(on->designs) == on->slots.none) {
                found.stuck = depth;
            }
        }

        static void write(world_type& w) {
            if (w.written == 0u) {
                w.table[w.slot] = ++w.responses;
                w.written       = 1u;
            }
        }

        static void post(world_type& w, std::size_t slot, result* found, int depth = 0) {
            auto look = copy_of(w);
            if (seam::waiting_design(look->designs, [](const design&, auto) {}) && found != nullptr
                && found->replaced < 0) {
                found->replaced = depth;
            }
            design d{nullptr, 0u, 0u};
            if (slot < N) {
                d            = design{k_words + slot, 1u, w.table[slot]};
                w.ever[slot] = 1u;
            }
            w.slots.post(w.designs, slot < N ? slot : w.slots.elsewhere, d);
            w.newest = d;
            if (slot == w.slot) {
                w.slot    = k_idle;
                w.written = 0u;
            }
        }

        void step(const world_type& w, std::size_t id, int depth, result& found) {
            char by[32];
            // The control thread.
            if (w.slot == k_idle) {
                auto              t    = copy_of(w);
                const std::size_t slot = t->slots.writable_slot(t->designs);
                if (slot != t->slots.none) {
                    t->slot = static_cast<std::uint8_t>(slot);
                }
                std::snprintf(by, sizeof by, slot < N ? "ask gives %d" : "ask gives none",
                              static_cast<int>(slot));
                visit(*t, id, depth, by, found);
            }
            else if (w.written == 0u) {
                auto t = copy_of(w);
                write(*t);
                std::snprintf(by, sizeof by, "write %d", static_cast<int>(w.slot));
                visit(*t, id, depth, by, found);
            }
            else {
                auto t = copy_of(w);
                post(*t, w.slot, &found, depth);
                std::snprintf(by, sizeof by, "post %d", static_cast<int>(w.slot));
                visit(*t, id, depth, by, found);
            }
            for (std::size_t s = 0; m_rules.again && s < N; ++s) {
                if (w.ever[s] != 0u && w.slot != s) {
                    auto t = copy_of(w);
                    if (m_rules.around) {
                        t->newest = design{k_words + s, 1u, t->table[s]};
                        t->designs.post(t->newest);
                    }
                    else {
                        post(*t, s, &found, depth);
                    }
                    std::snprintf(by, sizeof by, "post %d again", static_cast<int>(s));
                    visit(*t, id, depth, by, found);
                }
            }
            if (m_rules.nothing) {
                auto t = copy_of(w);
                post(*t, N, &found, depth);
                visit(*t, id, depth, "post none", found);
            }
            // The audio thread.
            {
                static const char* const names[4] = {"settled?", "take", "settled now?", "run"};
                auto                     t        = copy_of(w);
                if (!audio(*t) && found.stale < 0) {
                    found.stale = depth;
                }
                visit(*t, id, depth, names[w.at], found);
            }
            for (const std::uint32_t frames : {0u, 5u}) {
                if (w.at == 3u) {
                    auto t = copy_of(w);
                    if (!audio(*t, frames) && found.stale < 0) {
                        found.stale = depth;
                    }
                    visit(*t, id, depth, frames == 0u ? "run none" : "run five", found);
                }
            }
            if (m_rules.resets && w.at == 0u) {
                auto t = copy_of(w);
                for (auto& s : t->states) {
                    t->stage.reset(s);
                }
                visit(*t, id, depth, "reset the states", found);
            }
            // Neither running.
            if (m_rules.resets && w.at == 0u) {
                bool settled = true;
                for (const auto& s : w.states) {
                    settled = settled && w.stage.settled(s);
                }
                if (settled || m_rules.resets_early) {
                    auto              t    = copy_of(w);
                    const std::size_t slot = slot_of(t->stage.design_of());
                    t->slots.reset(t->designs, slot < N ? slot : t->slots.elsewhere);
                    t->newest = t->stage.design_of();
                    visit(*t, id, depth, "reset", found);
                }
            }
        }

        static bool wrong(const result& found) {
            return found.stale >= 0 || found.lost >= 0 || found.stuck >= 0;
        }

        void visit(world_type& w, std::size_t from, int depth, const char* by, result& found) {
            if (!m_seen.emplace(key_of(w), true).second) {
                return;
            }
            m_nodes.push_back(node{from, depth, by});
            const bool was = m_rules.to_stale ? found.stale >= 0 : wrong(found);
            check(w, depth, found);
            const std::size_t id = m_nodes.size() - 1;
            if (!was && (m_rules.to_stale ? found.stale >= 0 : wrong(found))) {
                std::vector<std::string> back;
                for (std::size_t n = id; n != 0; n = m_nodes[n].from) {
                    back.push_back(m_nodes[n].by);
                }
                std::reverse(back.begin(), back.end());
                for (const auto& s : back) {
                    found.path += found.path.empty() ? s : ", " + s;
                }
            }
            m_open.emplace_back(copy_of(w), id);
        }

        std::string key_of(const world_type& w) const {
            std::vector<std::uint64_t> g; // every generation held, in one order
            seam::words(w.designs, [&](auto v) { g.push_back(v); });
            seam::slot_words(w.slots, [&](auto v) { g.push_back(v); });
            std::string key;
            const auto  view = [&](const design& d) {
                key.push_back(static_cast<char>(slot_of(d)));
                key.push_back(as_it_was(w, d) ? '1' : '0');
            };
            auto look = copy_of(w);
            key.push_back(seam::waiting_design(look->designs,
                                               [&](const design& d, auto v) {
                                                   view(d);
                                                   g.push_back(v);
                                               })
                              ? 'd'
                              : '-');
            key.push_back(
                seam::waiting_notice(look->designs, [&](auto v) { g.push_back(v); }) ? 'w' : '-');
            view(w.stage.design_of());
            view(w.newest);
            for (const auto& s : w.states) {
                key.push_back(static_cast<char>(s.count));
                if (Rule == take_up::fades || Rule == take_up::fades_at_first) {
                    view(s.from);
                }
                if (Rule == take_up::steps_at_first || Rule == take_up::fades_at_first) {
                    view(s.count == 0u ? w.stage.design_of() : s.to); // which begins the hop
                }
            }
            for (std::size_t s = 0; s < N; ++s) {
                key.push_back(static_cast<char>(w.ever[s]));
            }
            key.push_back(static_cast<char>(w.slot));
            key.push_back(static_cast<char>(w.written));
            key.push_back(static_cast<char>(w.at));
            key.push_back(static_cast<char>(seam::first(w.slots)));
            if constexpr (std::is_same<Count, counted>::value) {
                std::vector<std::uint64_t> order = g;
                order.push_back(0u);
                std::sort(order.begin(), order.end());
                order.erase(std::unique(order.begin(), order.end()), order.end());
                for (auto& v : g) {
                    v = static_cast<std::uint64_t>(std::lower_bound(order.begin(), order.end(), v)
                                                   - order.begin());
                }
            }
            for (const auto v : g) {
                key.push_back(static_cast<char>(v));
            }
            return key;
        }

        rules                                                           m_rules;
        std::unordered_map<std::string, bool>                           m_seen;
        std::vector<node>                                               m_nodes;
        std::deque<std::pair<std::unique_ptr<world_type>, std::size_t>> m_open;
    };

    const char* name_of(take_up rule) {
        switch (rule) {
        case take_up::steps:
            return "steps";
        case take_up::fades:
            return "fades";
        case take_up::steps_at_first:
            return "steps at first";
        default:
            return "fades at first";
        }
    }

    std::string at(int steps) {
        return steps < 0 ? "never" : "in " + std::to_string(steps);
    }

    /// A row: closes with nothing stale, lost or stuck, or, `breaks`, is seen to go wrong.
    template <take_up Rule, std::size_t States, std::size_t N, typename Count = counted>
    void row(const rules& r, bool breaks = false) {
        search<Rule, States, N, Count> s(r);
        const auto                     found = s.run(g_most);
        const bool wrong = found.stale >= 0 || found.lost >= 0 || found.stuck >= 0;
        const bool pass  = found.unlike < 0 && (breaks ? wrong : found.closed && !wrong);
        g_fails += pass ? 0 : 1;
        std::printf("%s  %-14s %zu state%s, %zu slots, first %s: %7zu states%s, stale %s, lost %s, "
                    "stuck %s, replaced %s\n",
                    pass ? "PASS" : "FAIL", name_of(Rule), States, States == 1 ? " " : "s", N,
                    r.first_elsewhere ? "elsewhere" : "in slot 0", found.states,
                    found.closed ? ", closed" : "", at(found.stale).c_str(), at(found.lost).c_str(),
                    at(found.stuck).c_str(), at(found.replaced).c_str());
        if (!found.path.empty()) {
            std::printf("        %s\n", found.path.c_str());
        }
        std::fflush(stdout);
    }

    template <take_up Rule, std::size_t N>
    void both_starts(rules r) {
        for (const bool elsewhere : {false, true}) {
            r.first_elsewhere = elsewhere;
            row<Rule, 1, N>(r);
            row<Rule, 2, N>(r);
        }
    }

    template <std::size_t N>
    void every_rule(const rules& r) {
        both_starts<take_up::steps, N>(r);
        both_starts<take_up::fades, N>(r);
        both_starts<take_up::steps_at_first, N>(r);
        both_starts<take_up::fades_at_first, N>(r);
    }

} // namespace


int main(int argc, char** argv) {
    const int only = argc > 1 ? std::atoi(argv[1]) : 0;
    if (argc > 2) {
        g_most = std::strtoul(argv[2], nullptr, 10);
    }
    if (only == 0 || only == 1) {
        std::printf("1. A fresh table for every design\n");
        rules r;
        r.again = r.nothing = false;
        every_rule<2>(r);
        every_rule<3>(r);
    }
    if (only == 0 || only == 2) {
        std::printf("2. And designs held and posted again, designs of no slot, and resets\n");
        rules r;
        r.resets = true;
        every_rule<2>(r);
    }
    if (only == 0 || only == 3) {
        std::printf("3. The same with three slots\n");
        rules r;
        r.resets = true;
        both_starts<take_up::steps, 3>(r);
        both_starts<take_up::fades, 3>(r);
        row<take_up::steps_at_first, 1, 3>(r);
        row<take_up::fades_at_first, 1, 3>(r);
        r       = rules{};
        r.again = r.nothing = false;
        both_starts<take_up::steps, 4>(r); // four, a fresh table for every design
        both_starts<take_up::fades, 4>(r);
    }
    if (only == 0 || only == 4) {
        std::printf("4. What a host must not do, each seen to go wrong\n");
        rules r;
        r.again = r.nothing = false;
        r.names_one         = true;
        row<take_up::fades, 2, 2>(r, true);
        row<take_up::steps_at_first, 2, 2>(r, true);
        row<take_up::steps, 2, 2>(r); // but where the stage steps no state is asked anything
        r.names_one = false;
        r.on_a_copy = true;
        row<take_up::steps, 1, 2>(r, true);
        row<take_up::fades, 1, 2>(r, true);
        r.on_a_copy = false;
        r.again = r.around = true;
        row<take_up::steps, 1, 2>(r, true);
        row<take_up::fades, 1, 2>(r, true);
        r.again = r.around = false;
        r.resets = r.resets_early = true;
        row<take_up::fades, 1, 2>(r, true);
        row<take_up::steps, 1, 2>(r); // a stage that steps has always settled
    }
    if (only == 0 || only == 5) {
        std::printf("5. Generations that wrap, modulo 2^4, compared by the half range\n");
        rules r;
        r.again = r.nothing = false; // a post a slot: never half the range ahead
        row<take_up::steps, 1, 2, serial<4>>(r);
        row<take_up::fades, 1, 2, serial<4>>(r);
        row<take_up::fades, 1, 3, serial<4>>(r);
        r.nothing = true; // half the range of posts with no slot asked for
        row<take_up::steps, 1, 2, serial<4>>(r, true);
        row<take_up::fades, 1, 2, serial<4>>(r, true);
        r.to_stale = true;
        row<take_up::steps, 1, 2, serial<4>>(r, true);
        row<take_up::fades, 1, 2, serial<4>>(r, true);
    }
    std::printf("%d FAIL\n", g_fails);
    return g_fails;
}
