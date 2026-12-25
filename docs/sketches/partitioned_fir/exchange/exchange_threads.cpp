// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/exchange): sketch::exchange between two real threads.
//
// The control thread, in a loop: asks the bookkeeping for a free slot, writes that slot's table
// (3,000 words, each a function of the generation the design will be posted as and of the word's
// place), and posts a view of it. The audio thread, in a loop that stands for its callbacks:
// takes; where a design arrived, reads the table the stage held and the new one in full for one
// to four "callbacks" (a fade), releases, and reads the table it holds for none to three more
// before it takes again; where none arrived, reads the table it holds.
// Every word read is checked against the generation the audio thread believes the table to be:
// a word of another generation is storage the control thread wrote while the audio thread could
// read it. apply() itself reads the table the stage held, once, as it changes.
//
//   exchange_threads [takes] [takes across the wrap]
//
// runs 2 slots and 3 from generation 0 for `takes` designs applied, and again from generation
// 2^32 - 1000 for the second count, and prints a line a run. Built with EXCHANGE_SKETCH_MUTANT
// set it runs a broken rule or type (exchange_sketch.h says which; 4, one mailbox both ways, is
// this file's own), and a FAIL line is then the mutant caught. Built under the thread sanitizer
// the same program is the race check. Built with EXCHANGE_REPORTING it runs the exchange written
// for the purpose (exchange_reporting.h), with 3 slots and with 4.

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <type_traits>

#include "exchange_sketch.h"

#ifndef EXCHANGE_REPORTING
#define EXCHANGE_REPORTING 0
#endif
#if EXCHANGE_REPORTING
#include "exchange_reporting.h"
#endif

namespace {

    constexpr std::size_t k_words = 3000;

    /// What the exchange carries: a table design, a view of `count` words.
    struct table_design {
        const std::uint32_t* words;
        std::uint32_t        count;
    };

} // namespace

namespace catenae {

    template <>
    struct holds_view<table_design> : std::true_type {};

} // namespace catenae

namespace {

#if EXCHANGE_SKETCH_MUTANT == 4
    /// Mutant 4: one mailbox both ways. Each side posts into it and takes from it, dropping what
    /// is not for it, so each of the mailbox's sides has two threads.
    template <typename T>
    class one_box_exchange {
      public:
        std::uint32_t post(const T& design) noexcept {
            const std::uint32_t generation = m_posted + 1u;
            m_box.post(message{design, generation, 0u});
            m_posted = generation;
            return generation;
        }

        std::uint32_t posted() const noexcept {
            return m_posted;
        }

        std::uint32_t released() noexcept {
            static_cast<void>(m_box.take([this](const message& m) noexcept {
                if (m.kind == 1u) {
                    m_released = m.generation;
                }
            }));
            return m_released;
        }

        template <typename Apply>
        bool take(Apply&& apply) noexcept {
            bool arrived = false;
            static_cast<void>(m_box.take([&](const message& m) noexcept {
                if (m.kind == 0u) {
                    m_taken = m.generation;
                    apply(m.design);
                    arrived = true;
                }
            }));
            return arrived;
        }

        std::uint32_t taken() const noexcept {
            return m_taken;
        }

        void release() noexcept {
            if (m_taken != m_acknowledged) {
                m_box.post(message{T{}, m_taken, 1u});
                m_acknowledged = m_taken;
            }
        }

        void reset_at(std::uint32_t first) noexcept {
            m_box.reset();
            m_posted = m_released = m_taken = m_acknowledged = first;
        }

      private:
        struct message {
            T             design;
            std::uint32_t generation;
            std::uint32_t kind; // 0 a design, 1 an acknowledgement
        };

        catenae::mailbox<message> m_box{};
        std::uint32_t             m_posted       = 0u;
        std::uint32_t             m_released     = 0u;
        std::uint32_t             m_taken        = 0u;
        std::uint32_t             m_acknowledged = 0u;
    };

    using exchange_type = one_box_exchange<table_design>;
    template <std::size_t N>
    using slots_type = sketch::exchange_slots<N>;
#elif EXCHANGE_REPORTING
    // The exchange written for the purpose (exchange_reporting.h): a post that says whether it
    // replaced a design never taken, and the acknowledgement one atomic word.
    using exchange_type = sketch::reporting_exchange<table_design>;
    template <std::size_t N>
    using slots_type = sketch::reporting_slots<N>;
#else
    using exchange_type = sketch::exchange<table_design>;
    template <std::size_t N>
    using slots_type = sketch::exchange_slots<N>;
#endif

    std::uint32_t word_of(std::uint32_t generation, std::size_t place) noexcept {
        return generation * 0x9E3779B1u + static_cast<std::uint32_t>(place) * 0x85EBCA77u + 0x1234567u;
    }

    struct held {
        table_design  design;
        std::uint32_t generation;
    };

    struct outcome {
        std::uint64_t takes        = 0; // designs applied
        std::uint64_t posts        = 0;
        std::uint64_t misses       = 0; // the control thread found no free slot
        std::uint64_t most_misses  = 0; // the most in a row
        std::uint64_t tables_read  = 0;
        std::uint64_t tables_torn  = 0; // a table with a word of another generation
        std::uint64_t words_wrong  = 0;
        std::uint64_t out_of_order = 0; // a design taken that was not posted after the one before
        std::uint64_t miscounted   = 0; // a post whose generation was not the one its table was written for
        bool          stalled      = false;
    };

    /// Reads a whole table against the generation the audio thread holds it as.
    void read_table(const held& table, outcome& result) noexcept {
        std::uint64_t wrong = 0;
        for (std::size_t i = 0; i < table.design.count; ++i) {
            wrong += table.design.words[i] == word_of(table.generation, i) ? 0u : 1u;
        }
        ++result.tables_read;
        result.words_wrong += wrong;
        result.tables_torn += wrong != 0u ? 1u : 0u;
    }

    template <std::size_t N>
    struct shared {
        exchange_type                                     through;
        std::array<std::array<std::uint32_t, k_words>, N> tables;
        std::atomic<bool>                                 stop{false};
        std::atomic<std::uint64_t>                        progress{0};
    };

    template <std::size_t N>
    outcome run(std::uint64_t takes, std::uint32_t first) {
        static shared<N> world; // static: the tables are too large for a stack
        world.through.reset_at(first);
        world.stop.store(false);
        world.progress.store(0);
        for (std::size_t i = 0; i < k_words; ++i) {
            world.tables[0][i] = word_of(first, i);
        }
        outcome control_result;
        outcome audio_result;

        std::thread control([&] {
            slots_type<N> slots;
            slots.first_is(0, first);
            std::uint64_t in_a_row = 0;
            while (!world.stop.load(std::memory_order_relaxed)) {
#if EXCHANGE_SKETCH_MUTANT == 4
                const std::size_t slot = slots.free_slot(world.through.released());
#else
                const std::size_t slot = slots.acquire(world.through);
#endif
                if (slot == slots_type<N>::none) {
                    ++control_result.misses;
                    ++in_a_row;
                    control_result.most_misses =
                        in_a_row > control_result.most_misses ? in_a_row : control_result.most_misses;
                    std::this_thread::yield();
                    continue;
                }
                in_a_row                       = 0;
                const std::uint32_t generation = world.through.posted() + 1u;
                for (std::size_t i = 0; i < k_words; ++i) {
                    world.tables[slot][i] = word_of(generation, i);
                }
                const table_design design{world.tables[slot].data(), static_cast<std::uint32_t>(k_words)};
#if EXCHANGE_SKETCH_MUTANT == 4
                const std::uint32_t posted = world.through.post(design);
                slots.posted(slot, posted);
#else
                const std::uint32_t posted = slots.post(world.through, slot, design);
#endif
                control_result.miscounted += posted == generation ? 0u : 1u;
                ++control_result.posts;
            }
        });

        std::thread audio([&] {
            held          cur{table_design{world.tables[0].data(), static_cast<std::uint32_t>(k_words)}, first};
            held          old    = cur;
            std::uint32_t random = 0x2545F491u ^ first;
            while (audio_result.takes < takes && !world.stop.load(std::memory_order_relaxed)) {
                const bool took = world.through.take([&](const table_design& design) noexcept {
                    read_table(cur, audio_result); // apply() reads the table the stage held, as it changes
                    old            = cur;
                    cur.design     = design;
                    cur.generation = world.through.taken();
                });
                if (took) {
                    audio_result.out_of_order += sketch::generation_after(cur.generation, old.generation) ? 0u : 1u;
                    random ^= random << 13;
                    random ^= random >> 17;
                    random ^= random << 5;
                    const std::uint32_t callbacks = 1u + (random & 3u);
                    for (std::uint32_t c = 0; c < callbacks; ++c) { // the fade: both tables, in full
                        read_table(old, audio_result);
                        read_table(cur, audio_result);
                    }
                    world.through.release();
                    ++audio_result.takes;
                    world.progress.store(audio_result.takes, std::memory_order_relaxed);
                    for (std::uint32_t c = (random >> 8) & 3u; c != 0u; --c) { // callbacks at rest, no take
                        read_table(cur, audio_result);
                    }
                }
                else {
                    read_table(cur, audio_result); // a callback at rest
                }
            }
            world.stop.store(true);
        });

        // A run that makes no progress for 20 s has stalled (a mutant that loses a design or an
        // acknowledgement): stop it and say so. No time is reported.
        std::uint64_t seen  = 0;
        int           still = 0;
        while (!world.stop.load()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            const std::uint64_t now = world.progress.load();
            still                   = now == seen ? still + 1 : 0;
            seen                    = now;
            if (still >= 400) {
                audio_result.stalled = true;
                world.stop.store(true);
            }
        }
        control.join();
        audio.join();
        audio_result.posts       = control_result.posts;
        audio_result.misses      = control_result.misses;
        audio_result.most_misses = control_result.most_misses;
        audio_result.miscounted  = control_result.miscounted;
        return audio_result;
    }

    int g_fails = 0;

    void report(unsigned slots, const char* first, std::uint64_t asked, const outcome& r) {
        std::printf("   %-5u %-12s %10llu %10llu %11llu %12llu %10llu %12llu %6llu %12llu %9llu %s\n", slots, first,
                    static_cast<unsigned long long>(r.takes), static_cast<unsigned long long>(r.posts),
                    static_cast<unsigned long long>(r.posts - r.takes), static_cast<unsigned long long>(r.misses),
                    static_cast<unsigned long long>(r.most_misses), static_cast<unsigned long long>(r.tables_read),
                    static_cast<unsigned long long>(r.tables_torn), static_cast<unsigned long long>(r.words_wrong),
                    static_cast<unsigned long long>(r.out_of_order + r.miscounted), r.stalled ? "STALLED" : "");
        const bool pass = r.takes == asked && r.tables_torn == 0u && r.words_wrong == 0u && r.out_of_order == 0u
                          && r.miscounted == 0u && !r.stalled;
        std::printf("%s  %u slots from generation %s: %llu designs applied, no table torn, none out of order\n",
                    pass ? "PASS" : "FAIL", slots, first, static_cast<unsigned long long>(asked));
        std::fflush(stdout);
        g_fails += pass ? 0 : 1;
    }

} // namespace


int main(int argc, char** argv) {
    const std::uint64_t takes = argc > 1 ? std::strtoull(argv[1], nullptr, 10) : 1000000u;
    const std::uint64_t wrap  = argc > 2 ? std::strtoull(argv[2], nullptr, 10) : 100000u;
    std::printf("== sketch::%s between two threads, mutant %d, a table of %zu words ==\n",
                EXCHANGE_REPORTING ? "reporting_exchange" : "exchange", EXCHANGE_SKETCH_MUTANT, k_words);
    std::printf("   %-5s %-12s %10s %10s %11s %12s %10s %12s %6s %12s %9s\n", "slots", "generation 0", "takes", "posts",
                "never taken", "no free slot", "in a row", "tables read", "torn", "words wrong", "disorder");
#if EXCHANGE_REPORTING
    report(3, "0", takes, run<3>(takes, 0u));
    report(4, "0", takes, run<4>(takes, 0u));
    if (wrap != 0u) {
        report(3, "2^32 - 1000", wrap, run<3>(wrap, 0xFFFFFC18u));
        report(4, "2^32 - 1000", wrap, run<4>(wrap, 0xFFFFFC18u));
    }
#else
    report(2, "0", takes, run<2>(takes, 0u));
    report(3, "0", takes, run<3>(takes, 0u));
    if (wrap != 0u) {
        report(2, "2^32 - 1000", wrap, run<2>(wrap, 0xFFFFFC18u));
        report(3, "2^32 - 1000", wrap, run<3>(wrap, 0xFFFFFC18u));
    }
#endif
    std::printf("%d FAIL\n", g_fails);
    return g_fails;
}
