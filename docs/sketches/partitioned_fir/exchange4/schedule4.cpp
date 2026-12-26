// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/exchange4): how fast designs pass, by a schedule on one
// thread. The control thread's turn is before every callback, with a design ready at each: it asks
// for a table, writes it and posts. Then take_into() and a run of one callback. A hop is 1, 2, 4 or
// 8 callbacks. Counted: the callbacks until the last of 1,000 designs has settled, the most turns
// in a row that found no table to write, and how many of the designs a hop was written with.
//
// The audio thread's part: `before`, the states asked ahead of the take alone, which is the draft's
// order; `both`, asked again where a design was set, which is take_into(); and `twice`, take_into()
// called ahead of the run and again after it.
//
// Then a table waited for while designs of no slot go by, one ahead of every callback: how many
// callbacks until the table before them may be written, of 1,000.

#include <cstdint>
#include <cstdio>

#include "exchange4.h"
#include "fixture4.h"
#include "seam4.h"

namespace {

    using fixture4::design;
    using fixture4::take_up;

    std::uint32_t g_tables[3][1];
    std::uint32_t g_elsewhere[1000]; // tables of no slot, each its own view

    enum class part { before, both, twice };

    template <take_up Rule, std::uint32_t Hop, std::size_t N>
    void row(const char* name, part order) {
        using stage_type = fixture4::stage<Rule, Hop>;
        sketch4::exchange<design>  designs;
        sketch4::exchange_slots<N> slots;
        g_tables[0][0] = fixture4::word_of(0u, 0u);
        stage_type                 stage{design{g_tables[0], 1u, 0u}};
        typename stage_type::state st;
        stage.reset(st);
        fixture4::heard h{};
        std::uint32_t   posted = 0, callbacks = 0, waited = 0, most = 0;
        const auto      read = [](const design& d) {
            return d.words[0] == fixture4::word_of(d.stamp, 0u) ? std::uint64_t{0}
                                                                     : std::uint64_t{1};
        };
        while (posted < 1000u || stage.design_of().stamp != 1000u || !stage.settled(st)) {
            if (posted < 1000u) {
                const std::size_t slot = slots.writable_slot(designs);
                if (slot != slots.none) {
                    ++posted;
                    g_tables[slot][0] = fixture4::word_of(posted, 0u);
                    slots.post(designs, slot, design{g_tables[slot], 1u, posted});
                    waited = 0;
                }
                else {
                    ++waited;
                    most = waited > most ? waited : most;
                }
            }
            if (order != part::before) {
                designs.take_into(stage, st);
            }
            else {
                sketch4::seam::ask(designs, stage, st);
                sketch4::seam::set(designs, stage);
            }
            stage.run(st, 1u, h, read);
            if (order == part::twice) {
                designs.take_into(stage, st);
            }
            ++callbacks;
        }
        std::printf(
            "%-14s %u a hop, %zu slots, %-6s  %5u callbacks, %u waited at most, %4llu heard, "
            "%llu wrong\n",
            name, Hop, N,
            order == part::before ? "before"
            : order == part::both ? "both"
                                  : "twice",
            callbacks, most, static_cast<unsigned long long>(h.alone),
            static_cast<unsigned long long>(h.wrong));
    }

    template <take_up Rule, std::uint32_t Hop>
    void rows(const char* name) {
        for (const part order : {part::before, part::both, part::twice}) {
            row<Rule, Hop, 2>(name, order);
        }
        for (const part order : {part::before, part::both, part::twice}) {
            row<Rule, Hop, 3>(name, order);
        }
    }

    template <take_up Rule>
    void waits(const char* name) {
        using stage_type = fixture4::stage<Rule, 4>;
        sketch4::exchange<design>  designs;
        sketch4::exchange_slots<2> slots;
        stage_type                 stage{design{g_tables[0], 1u, 0u}};
        typename stage_type::state st;
        stage.reset(st);
        fixture4::heard h{};
        const auto      read = [](const design&) { return std::uint64_t{0}; };
        stage.run(st, 1u, h, read); // a hop is in progress
        slots.post(designs, 1, design{g_tables[1], 1u, 1u});
        designs.take_into(stage, st);
        std::uint32_t callbacks = 0;
        while (callbacks < 1000u && slots.writable_slot(designs) == slots.none) {
            const std::uint32_t* no_slots = &g_elsewhere[callbacks];
            slots.post(designs, slots.elsewhere, design{no_slots, 1u, 2u + callbacks});
            designs.take_into(stage, st);
            stage.run(st, 1u, h, read);
            ++callbacks;
        }
        std::printf(
            "%-14s 4 a hop, 2 slots, a new design of no slot ahead of every callback: a table "
            "%s%u callbacks\n",
            name, callbacks == 1000u ? "not in " : "in ", callbacks);
    }

    template <take_up Rule>
    void hops(const char* name) {
        rows<Rule, 1>(name);
        rows<Rule, 2>(name);
        rows<Rule, 4>(name);
        rows<Rule, 8>(name);
    }

} // namespace


int main() {
    hops<take_up::steps>("steps");
    hops<take_up::fades>("fades");
    hops<take_up::steps_at_first>("steps at first");
    hops<take_up::fades_at_first>("fades at first");
    waits<take_up::steps>("steps");
    waits<take_up::fades>("fades");
    waits<take_up::steps_at_first>("steps at first");
    waits<take_up::fades_at_first>("fades at first");
    return 0;
}
