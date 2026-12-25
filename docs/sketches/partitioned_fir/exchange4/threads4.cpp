// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/exchange4): the exchange between two real threads. The
// control thread asks for a table, writes its 1,000 words and posts a design of it, 10,000 times a
// row, with a design it holds posted again and a design of no slot posted now and then. The audio
// thread calls take_into() and runs the fixture's states in callbacks of 0 to 2 hops and more, and
// each hop reads every word of every table it needs. A word that is not its design's is counted;
// under the thread sanitizer a table read while it is written is a report.
//
// Nothing but the exchange passes between the two while they run: the audio thread is told the last
// design's stamp by an atomic word written once, after the last post.
//
//   threads4 [DESIGNS] [ROW]         10,000 designs and every row where they are not given

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <thread>

#include "exchange4.h"
#include "fixture4.h"

namespace {

    using fixture4::design;
    using fixture4::take_up;

    constexpr std::uint32_t k_words   = 1000;
    constexpr std::uint32_t k_hop     = 64;
    constexpr std::uint32_t k_seconds = 30; // a row that runs longer has stalled, and is the last

    int  g_fails   = 0;
    bool g_stalled = false;

    /// A generator of its own a thread: xorshift.
    struct numbers {
        std::uint32_t x;

        std::uint32_t below(std::uint32_t n) noexcept {
            x ^= x << 13;
            x ^= x >> 17;
            x ^= x << 5;
            return x % n;
        }
    };

    std::uint64_t read_table(const design& d) noexcept {
        std::uint64_t wrong = 0;
        for (std::uint32_t i = 0; i < d.count; ++i) {
            wrong += d.words[i] != fixture4::word_of(d.stamp, i) ? 1u : 0u;
        }
        return wrong;
    }

    template <std::size_t N>
    struct shared {
        sketch4::exchange<design>  designs;
        std::uint32_t              tables[N][k_words];
        std::uint32_t              constant[k_words]; // no slot's
        std::atomic<std::uint32_t> last{0u};          // the last design's stamp, once it is posted
        std::atomic<bool>          stalled{false};
    };

    void write_table(std::uint32_t* table, std::uint32_t stamp) noexcept {
        for (std::uint32_t i = 0; i < k_words; ++i) {
            table[i] = fixture4::word_of(stamp, i);
        }
    }

    template <std::size_t N>
    void control(shared<N>& s, sketch4::exchange_slots<N>& slots, std::uint32_t designs,
                 std::uint32_t& posts) {
        numbers       random{0x9E3779B9u};
        design        held[N]{};
        std::uint32_t stamp = 1u;
        const auto    until = std::chrono::steady_clock::now() + std::chrono::seconds(k_seconds);
        for (std::uint32_t n = 0; n < designs; ++n) {
            std::size_t slot = slots.writable_slot(s.designs);
            while (slot == slots.none) {
                if (std::chrono::steady_clock::now() > until) {
                    s.stalled.store(true, std::memory_order_relaxed);
                    return;
                }
                std::this_thread::yield();
                slot = slots.writable_slot(s.designs);
            }
            ++stamp;
            held[slot] = design{};
            write_table(s.tables[slot], stamp);
            held[slot] = design{s.tables[slot], k_words, stamp};
            slots.post(s.designs, slot, held[slot]);
            ++posts;
            design              newest = held[slot];
            const std::uint32_t also   = random.below(16u);
            if (also < 2u) { // one it holds, of any slot
                const std::size_t other = random.below(static_cast<std::uint32_t>(N));
                if (held[other].count != 0u) {
                    newest = held[other];
                    slots.post(s.designs, other, newest);
                    ++posts;
                }
            }
            else if (also == 2u) {
                newest = design{nullptr, 0u, ++stamp};
                slots.post(s.designs, slots.elsewhere, newest);
                ++posts;
            }
            if (n + 1u == designs) {
                s.last.store(newest.stamp, std::memory_order_relaxed);
            }
        }
    }

    template <take_up Rule, std::size_t States, std::size_t N>
    void row(const char* name, bool elsewhere, std::uint32_t designs) {
        using stage_type             = fixture4::stage<Rule, k_hop>;
        auto                       s = std::make_unique<shared<N>>();
        sketch4::exchange_slots<N> slots;
        write_table(s->tables[0], 1u);
        write_table(s->constant, 1u);
        stage_type stage{design{elsewhere ? s->constant : s->tables[0], k_words, 1u}};
        typename stage_type::state states[States];
        for (std::size_t i = 0; i < States; ++i) {
            stage.reset(states[i]);
            states[i].count = static_cast<std::uint32_t>(i) * 24u; // out of step
        }
        if (elsewhere) {
            slots.reset(s->designs, slots.elsewhere);
        }
        fixture4::heard h{};
        std::uint32_t   posts = 0, taken = 0;
        std::thread     audio([&] {
            numbers    random{0x2545F491u};
            const auto settled = [&] {
                bool all = true;
                for (const auto& st : states) {
                    all = all && stage.settled(st);
                }
                return all;
            };
            for (;;) {
                const std::uint32_t last = s->last.load(std::memory_order_relaxed);
                if (s->stalled.load(std::memory_order_relaxed)) {
                    return;
                }
                bool set = false;
                if constexpr (States == 1) {
                    set = s->designs.take_into(stage, states[0]);
                }
                else {
                    set = s->designs.take_into(stage, states[0], states[1]);
                }
                taken += set ? 1u : 0u;
                if (last != 0u && stage.design_of().stamp == last && settled()) {
                    return;
                }
                const std::uint32_t frames =
                    random.below(5u) == 0u ? random.below(k_hop * 5u / 2u) : k_hop / 4u;
                for (auto& st : states) {
                    stage.run(st, frames, h, read_table);
                }
                if (!set) { // so a machine with more to do than cores lets the other side in
                    std::this_thread::yield();
                }
            }
        });
        control(*s, slots, designs, posts);
        audio.join();
        const bool stalled = s->stalled.load();
        const bool pass    = h.wrong == 0u && !stalled;
        g_fails += pass ? 0 : 1;
        g_stalled = stalled;
        std::printf("%s  %-14s %zu state%s, %zu slots, first %s: %u tables written, %u posts, %u "
                    "taken, %llu tables read, %llu words wrong%s\n",
                    pass ? "PASS" : "FAIL", name, States, States == 1 ? " " : "s", N,
                    elsewhere ? "elsewhere" : "in slot 0", designs, posts, taken,
                    static_cast<unsigned long long>(h.tables),
                    static_cast<unsigned long long>(h.wrong), stalled ? ", STALLED" : "");
        std::fflush(stdout);
    }

} // namespace


int main(int argc, char** argv) {
    const std::uint32_t designs =
        argc > 1 ? static_cast<std::uint32_t>(std::strtoul(argv[1], nullptr, 10)) : 10000u;
    const int  only = argc > 2 ? std::atoi(argv[2]) : 0;
    int        n    = 0;
    const auto run  = [&](auto&& call) {
        ++n;
        if ((only == 0 || only == n) && !g_stalled) {
            call();
        }
    };
    run([&] { row<take_up::steps, 1, 2>("steps", false, designs); });
    run([&] { row<take_up::steps, 1, 2>("steps", true, designs); });
    run([&] { row<take_up::steps, 2, 3>("steps", false, designs); });
    run([&] { row<take_up::fades, 1, 2>("fades", false, designs); });
    run([&] { row<take_up::fades, 1, 2>("fades", true, designs); });
    run([&] { row<take_up::fades, 1, 3>("fades", false, designs); });
    run([&] { row<take_up::fades, 2, 2>("fades", false, designs); });
    run([&] { row<take_up::fades, 2, 3>("fades", false, designs); });
    run([&] { row<take_up::steps_at_first, 1, 2>("steps at first", false, designs); });
    run([&] { row<take_up::fades_at_first, 1, 2>("fades at first", false, designs); });
    run([&] { row<take_up::fades_at_first, 2, 3>("fades at first", false, designs); });
    std::printf("%d FAIL\n", g_fails);
    return g_fails;
}
