// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/exchange): sketch::exchange on one core, a timer
// interrupt one side and the main loop the other, each way round, on a Cortex-M board under QEMU
// (tests/bare_metal/interrupt.cpp is the tree's own image of the kind, for a mailbox). The image
// prints a line a run and a count of FAILs; it is judged by what it prints.
//
//   the interrupt is the control side   each tick: a free slot, its table of 256 words written,
//                                       a view of it posted. The main loop, the audio side:
//                                       takes, reads the table it held and the new one in full
//                                       for one to four passes (a fade), releases, and reads the
//                                       table it holds until the next design. A tick lands
//                                       anywhere in those reads.
//   the interrupt is the audio side     each tick is a callback: it takes where its stage has
//                                       settled, reads the tables it holds in full, and releases
//                                       one to four ticks after a take. The main loop, the control
//                                       side: a free slot, its table written, posted. A tick
//                                       lands anywhere in that write.
//
// Each with 2 slots and with 3, until 3,000 designs are applied. Every word read is checked
// against the generation the audio side holds the table as.

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <type_traits>

#include "catenae/compiler.h"
#include "exchange_reporting.h"
#include "exchange_sketch.h"

namespace {

    constexpr std::size_t   k_words = 256;
    constexpr std::size_t   k_slots = 3;
    constexpr std::uint32_t k_takes = 3000;

    struct table_design {
        const std::uint32_t* words;
        std::uint32_t        count;
    };

    /// A design of `Bytes` bytes that holds a view, for the sizes this target gives.
    template <std::size_t Bytes>
    struct design_of {
        const float*  table;
        unsigned char rest[Bytes - sizeof(const float*)];
    };

} // namespace

namespace catenae {

    template <>
    struct holds_view<table_design> : std::true_type {};

    template <std::size_t Bytes>
    struct holds_view<design_of<Bytes>> : std::true_type {};

} // namespace catenae

namespace {

    struct held {
        table_design  design;
        std::uint32_t generation;
    };

    struct audio_side {
        held          cur;
        held          old;
        std::uint32_t fade_left; // the interrupt's stage: callbacks until it has settled
        std::uint32_t random;
        std::uint32_t takes;
        std::uint32_t tables_read;
        std::uint32_t tables_torn;
        std::uint32_t words_wrong;
        std::uint32_t out_of_order;
    };

    struct control_side {
        std::uint32_t slots; // 2 or 3 of the three tables
        std::uint32_t posts;
        std::uint32_t misses;
        std::uint32_t in_a_row;
        std::uint32_t most_misses;
        std::uint32_t miscounted;
    };

    CATENAE_CONSTINIT sketch::exchange<table_design> s_through;
    CATENAE_CONSTINIT sketch::exchange_slots<2> s_two;
    CATENAE_CONSTINIT sketch::exchange_slots<3>             s_three;
    std::array<std::array<std::uint32_t, k_words>, k_slots> s_tables;
    audio_side                                              s_audio;
    control_side                                            s_control;
    std::atomic<std::uint32_t> s_mode{0u};  // 0 no run; 1 the interrupt is the control side; 2 the audio side
    std::atomic<std::uint32_t> s_ticks{0u}; // the interrupts taken in this run

    std::uint32_t word_of(std::uint32_t generation, std::size_t place) noexcept {
        return generation * 0x9E3779B1u + static_cast<std::uint32_t>(place) * 0x85EBCA77u + 0x1234567u;
    }

    void read_table(const held& table) noexcept {
        std::uint32_t wrong = 0;
        for (std::size_t i = 0; i < table.design.count; ++i) {
            wrong += table.design.words[i] == word_of(table.generation, i) ? 0u : 1u;
        }
        ++s_audio.tables_read;
        s_audio.words_wrong += wrong;
        s_audio.tables_torn += wrong != 0u ? 1u : 0u;
    }

    std::uint32_t next_random() noexcept {
        std::uint32_t r = s_audio.random;
        r ^= r << 13;
        r ^= r >> 17;
        r ^= r << 5;
        s_audio.random = r;
        return r;
    }

    /// The control side's whole turn: a free slot, its table written, a view of it posted.
    void control_turn() noexcept {
        const std::size_t none = s_control.slots;
        const std::size_t slot = s_control.slots == 2u ? s_two.acquire(s_through) : s_three.acquire(s_through);
        if (slot == none) {
            ++s_control.misses;
            ++s_control.in_a_row;
            s_control.most_misses =
                s_control.in_a_row > s_control.most_misses ? s_control.in_a_row : s_control.most_misses;
            return;
        }
        s_control.in_a_row             = 0u;
        const std::uint32_t generation = s_through.posted() + 1u;
        for (std::size_t i = 0; i < k_words; ++i) {
            s_tables[slot][i] = word_of(generation, i);
        }
        const table_design  design{s_tables[slot].data(), static_cast<std::uint32_t>(k_words)};
        const std::uint32_t posted =
            s_control.slots == 2u ? s_two.post(s_through, slot, design) : s_three.post(s_through, slot, design);
        s_control.miscounted += posted == generation ? 0u : 1u;
        ++s_control.posts;
    }

    /// The audio side's take: the stage holds the new design beside the one it held.
    bool audio_take() noexcept {
        const bool took = s_through.take([](const table_design& design) noexcept {
            read_table(s_audio.cur); // apply() reads the table the stage held, as it changes
            s_audio.old            = s_audio.cur;
            s_audio.cur.design     = design;
            s_audio.cur.generation = s_through.taken();
        });
        if (took) {
            s_audio.out_of_order += sketch::generation_after(s_audio.cur.generation, s_audio.old.generation) ? 0u : 1u;
            ++s_audio.takes;
        }
        return took;
    }

    /// The SysTick registers of an Armv7-M or Armv8-M core: control and status, reload value, current
    /// value.
    struct systick_registers {
        std::uint32_t ctrl;
        std::uint32_t load;
        std::uint32_t val;
    };

    constexpr std::uintptr_t k_systick      = 0xE000E010u;
    constexpr std::uintptr_t k_icsr         = 0xE000ED04u; // interrupt control and state
    constexpr std::uint32_t  k_clear_pended = 1u << 25;    // PENDSTCLR
    constexpr std::uint32_t  k_enable       = 1u;
    constexpr std::uint32_t  k_interrupt    = 2u;
    constexpr std::uint32_t  k_core         = 4u;

    volatile systick_registers& systick() noexcept {
        return *reinterpret_cast<volatile systick_registers*>(k_systick);
    }

    void timer(bool on) noexcept {
        systick().ctrl = 0u;
        if (on) {
            systick().load = 4999u; // a tick every 5,000 processor clocks
            systick().val  = 0u;
            systick().ctrl = k_enable | k_interrupt | k_core;
        }
        else {
            *reinterpret_cast<volatile std::uint32_t*>(k_icsr) = k_clear_pended;
        }
    }

} // namespace


extern "C" void SysTick_Handler(void);


extern "C" void SysTick_Handler(void) { // the vector's name, which the startup declares weak
    const std::uint32_t mode = s_mode.load(std::memory_order_relaxed);
    if (mode == 1u) {
        control_turn();
    }
    else if (mode == 2u) {
        // A callback: take where the stage has settled, read what it holds, release when it settles.
        if (s_audio.fade_left == 0u && s_audio.takes < k_takes && audio_take()) {
            s_audio.fade_left = 1u + (next_random() & 3u);
        }
        read_table(s_audio.cur);
        if (s_audio.fade_left != 0u) {
            read_table(s_audio.old);
            if (--s_audio.fade_left == 0u) {
                s_through.release();
            }
        }
    }
    else {
        return; // a tick pending when the run stopped the timer
    }
    s_ticks.fetch_add(1u, std::memory_order_relaxed);
}


namespace {

    int g_fails = 0;

    void begin(std::uint32_t slots) noexcept {
        s_through.reset();
        s_two.first_is(0);
        s_three.first_is(0);
        for (std::size_t i = 0; i < k_words; ++i) {
            s_tables[0][i] = word_of(0u, i);
        }
        s_audio         = audio_side{};
        s_audio.cur     = held{table_design{s_tables[0].data(), static_cast<std::uint32_t>(k_words)}, 0u};
        s_audio.old     = s_audio.cur;
        s_audio.random  = 0x2545F491u;
        s_control       = control_side{};
        s_control.slots = slots;
        s_ticks.store(0u);
    }

    void report(const char* interrupt_is, std::uint32_t slots) {
        std::printf("   %-8s %5u %8u %8u %8u %11u %12u %10u %12u %6u %12u %9u\n", interrupt_is,
                    static_cast<unsigned>(slots), static_cast<unsigned>(s_ticks.load()),
                    static_cast<unsigned>(s_audio.takes), static_cast<unsigned>(s_control.posts),
                    static_cast<unsigned>(s_control.posts - s_audio.takes), static_cast<unsigned>(s_control.misses),
                    static_cast<unsigned>(s_control.most_misses), static_cast<unsigned>(s_audio.tables_read),
                    static_cast<unsigned>(s_audio.tables_torn), static_cast<unsigned>(s_audio.words_wrong),
                    static_cast<unsigned>(s_audio.out_of_order + s_control.miscounted));
        const bool pass = s_audio.takes == k_takes && s_audio.tables_torn == 0u && s_audio.words_wrong == 0u
                          && s_audio.out_of_order == 0u && s_control.miscounted == 0u;
        std::printf("%s  the interrupt the %s side, %u slots: %u designs applied, no table torn, none out of order\n",
                    pass ? "PASS" : "FAIL", interrupt_is, static_cast<unsigned>(slots), static_cast<unsigned>(k_takes));
        g_fails += pass ? 0 : 1;
    }

    /// The interrupt posts; the main loop takes, fades, releases and reads.
    void interrupt_is_control(std::uint32_t slots) {
        begin(slots);
        s_mode.store(1u);
        timer(true);
        while (s_audio.takes < k_takes) {
            if (audio_take()) {
                const std::uint32_t passes = 1u + (next_random() & 3u);
                for (std::uint32_t pass = 0; pass < passes; ++pass) { // the fade: both tables, in full
                    read_table(s_audio.old);
                    read_table(s_audio.cur);
                }
                s_through.release();
            }
            else {
                read_table(s_audio.cur);
            }
        }
        s_mode.store(0u);
        timer(false);
        report("control", slots);
    }

    /// The interrupt takes, reads and releases; the main loop posts.
    void interrupt_is_audio(std::uint32_t slots) {
        begin(slots);
        s_mode.store(2u);
        timer(true);
        // The interrupt alone writes the audio side's words; the main loop reads two of them
        // through a volatile, the single core's own order being all it needs.
        const volatile std::uint32_t& takes     = s_audio.takes;
        const volatile std::uint32_t& fade_left = s_audio.fade_left;
        while (takes < k_takes || fade_left != 0u) {
            control_turn();
        }
        s_mode.store(0u);
        timer(false);
        report("audio", slots);
    }

} // namespace


int main() {
    std::printf("== sketch::exchange, a timer interrupt one side and the main loop the other, mutant %d ==\n",
                EXCHANGE_SKETCH_MUTANT);
    std::printf("   bytes on this target, a pointer of %u: exchange of a design of 16 bytes %u, of 64 %u, of 256 %u; "
                "reporting_exchange %u, %u, %u; exchange_slots<2> %u, <3> %u\n",
                static_cast<unsigned>(sizeof(void*)), static_cast<unsigned>(sizeof(sketch::exchange<design_of<16>>)),
                static_cast<unsigned>(sizeof(sketch::exchange<design_of<64>>)),
                static_cast<unsigned>(sizeof(sketch::exchange<design_of<256>>)),
                static_cast<unsigned>(sizeof(sketch::reporting_exchange<design_of<16>>)),
                static_cast<unsigned>(sizeof(sketch::reporting_exchange<design_of<64>>)),
                static_cast<unsigned>(sizeof(sketch::reporting_exchange<design_of<256>>)),
                static_cast<unsigned>(sizeof(sketch::exchange_slots<2>)),
                static_cast<unsigned>(sizeof(sketch::exchange_slots<3>)));
    std::printf("   %-8s %5s %8s %8s %8s %11s %12s %10s %12s %6s %12s %9s\n", "interrupt", "slots", "ticks", "takes",
                "posts", "never taken", "no free slot", "in a row", "tables read", "torn", "words wrong", "disorder");
    interrupt_is_control(2u);
    interrupt_is_control(3u);
    interrupt_is_audio(2u);
    interrupt_is_audio(3u);
    std::printf("%d FAIL\n", g_fails);
    return g_fails;
}
