/// @file frame_clock_interrupt.cpp
/// @brief A timer interrupt as the frame clock's audio side and the main loop as its reader: the
/// deployment on one core in which a reader must read again (PLAN.md 6.3, 7.3). Built on the
/// bare-metal legs only, as an image of its own, one GoogleTest test.
///
/// SysTick's handler is the audio side. Each time it runs it publishes two buffers, `begin` and
/// `end` twice, as an audio side that fell a buffer behind does. Two are needed: the clock's state
/// is two slots, a buffer is written to the slot the latest does not name, so the slot a reader
/// is reading is written only by the second buffer published under it. The main loop stamps in a
/// tight loop. Every buffer is 96 frames and begins 50,000 ticks after the one before, which at
/// the clock's 3125 ticks in 6 frames are 96 frames exactly, so whichever buffer a stamp is
/// reckoned from, the stamp of a reading t is floor(6 t / 3125), and a stamp made of one buffer's
/// frame and another's reading is 192 frames or more away from it. The test asks that every stamp
/// is that frame, by a comparison of two products in 64 bits.
///
/// A stamp can only be wrong where the interrupt comes between the reader's load of the slot's
/// frame and its load of the slot's reading, two loads a few instructions apart, with no branch
/// between them. QEMU takes an interrupt only between two translation blocks, and those two
/// loads are in one, so under the emulator's usual command this image could not fail. CTest runs
/// it with `-accel tcg,one-insn-per-tb=on`, which makes every instruction a translation block of
/// its own. The image checks that for itself: each turn of its loop loads the handler's count of
/// its runs twice, in two adjacent instructions, and counts the turns in which the two differ. It
/// runs until 16 have, so the interrupt has come between two given adjacent instructions 16
/// times, or until the handler has run 40,000 times, and fails if fewer than 16 did, since such a
/// run shows nothing. Both counts are of interrupts and neither of time: the 16 turns take some
/// hundreds to some thousands of interrupts, by the board (docs/design/midi.md 7.1 has the runs
/// and their command). The interrupt comes every 10,000 processor clocks, 0.3 ms to 0.5 ms by the
/// board, long enough that a loaded host still runs the loop between two of them. A clock whose
/// reader uses its slot without reading the count again fails the image with wrong stamps;
/// without the flag the same clock gives none, and the image fails on its own count instead.
//
// Copyright 2026 Timothy Place

#include <cinttypes>
#include <cstdint>
#include <cstdio>

#include <gtest/gtest.h>

#include "catenae/compiler.h"
#include "catenae/frame_clock.h"

namespace {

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

    constexpr std::uint32_t k_numerator   = 3125u;  // ticks in
    constexpr std::uint32_t k_denominator = 6u;     // this many frames
    constexpr std::uint32_t k_frames      = 96u;    // a buffer's frames
    constexpr std::uint32_t k_ticks       = 50000u; // and its ticks: 96 frames exactly
    constexpr std::uint32_t k_enough      = 16u;    // turns an interrupt split, and the run ends
    constexpr std::uint32_t k_most        = 40000u; // interrupts, at most
    constexpr std::uint32_t k_reload      = 9999u;  // an interrupt every 10,000 processor clocks

    static_assert(static_cast<std::uint64_t>(k_ticks) * k_denominator
                      == static_cast<std::uint64_t>(k_frames) * k_numerator,
                  "a buffer's ticks are its frames exactly, so every buffer gives a reading one stamp");

    static_assert(static_cast<std::uint64_t>(k_most + 1u) * 2u * k_ticks < 0x100000000u,
                  "the handler's counter does not wrap in a run, so a reading's frame is one product away");

    constexpr catenae::frame_clock k_clock =
        catenae::frame_clock::from_spec({k_numerator, k_denominator, k_frames}).value();

    catenae::frame_clock_state s_clock{};
    std::uint32_t              s_now;  // the counter: the handler's, a buffer's ticks more at each buffer
    std::uint32_t              s_runs; // the handler's count of its runs

} // namespace


/// The timer's interrupt, the audio side: two buffers published, each a buffer's ticks after the
/// one before.
extern "C" void SysTick_Handler(void);


extern "C" void SysTick_Handler(void) { // the vector's name, which the startup declares weak
    std::uint32_t now = catenae::detail::atomic_load_relaxed(s_now);
    for (std::uint32_t buffer = 0; buffer < 2u; ++buffer) {
        static_cast<void>(k_clock.begin(s_clock, now));
        k_clock.end(s_clock, k_frames);
        now += k_ticks;
    }
    catenae::detail::atomic_store_relaxed(s_now, now);
    catenae::detail::atomic_store_relaxed(s_runs, catenae::detail::atomic_load_relaxed(s_runs) + 1u);
}


namespace {

    /// Whether `stamp` is floor(6 t / 3125), the frame the reading `t` falls in, by two products
    /// in 64 bits and no division: the clock's own conversion is not asked.
    bool is_frame_of(std::uint32_t stamp, std::uint32_t t) noexcept {
        const std::uint64_t scaled = static_cast<std::uint64_t>(t) * k_denominator;
        const std::uint64_t floor  = static_cast<std::uint64_t>(stamp) * k_numerator;
        return floor <= scaled && scaled - floor < k_numerator;
    }

    // The audio side interrupts a reader on one core, two buffers at a time: the reader reads
    // again, and no stamp is made of one buffer's frame and another's reading.
    // @relation(CAT-FRAME-CLOCK-004, scope=function)
    TEST(frame_clock_interrupt, AReaderTheAudioSideInterruptsReadsAgain) {
        systick().ctrl = 0u;
        systick().load = k_reload;
        systick().val  = 0u;
        systick().ctrl = k_enable | k_interrupt | k_core;
        while (catenae::detail::atomic_load_acquire(s_clock.published) == 0u) { // before any buffer a stamp is 0
        }
        std::uint32_t stamps  = 0; // stamps taken
        std::uint32_t wrong   = 0; // those not their reading's frame
        std::uint32_t crossed = 0; // those the handler ran under
        std::uint32_t split   = 0; // turns in which the handler ran between two adjacent loads
        std::uint32_t part    = 0; // the reading's part of a buffer
        std::uint32_t one     = 0; // the handler's runs, as each turn begins
        while (one < k_most && split < k_enough) {
            // Two loads of one word, adjacent: they differ only where the interrupt came between them.
            one                     = catenae::detail::atomic_load_relaxed(s_runs);
            const std::uint32_t two = catenae::detail::atomic_load_relaxed(s_runs);
            split += one == two ? 0u : 1u;
            // A reading anywhere in the buffer after the latest, so stamps fall within buffers.
            part                        = part + 7919u < k_ticks ? part + 7919u : part + 7919u - k_ticks;
            const std::uint32_t reading = catenae::detail::atomic_load_relaxed(s_now) + part;
            const std::uint32_t stamp   = k_clock.stamp(s_clock, reading);
            const std::uint32_t after   = catenae::detail::atomic_load_relaxed(s_runs);
            ++stamps;
            crossed += after == two ? 0u : 1u;
            wrong += is_frame_of(stamp, reading) ? 0u : 1u;
        }
        systick().ctrl = 0u;
        std::printf("catenae_frame_clock_interrupt: %" PRIu32 " stamps, %" PRIu32 " wrong; %" PRIu32
                    " interrupts, %" PRIu32 " buffers, %" PRIu32 " stamps taken across one, %" PRIu32
                    " turns split between two adjacent instructions\n",
                    stamps, wrong, s_runs, s_clock.published, crossed, split);
        EXPECT_EQ(wrong, 0u) << "a stamp made of one buffer's frame and another's reading";
        EXPECT_GT(crossed, 0u);
        EXPECT_GE(split, k_enough)
            << "the interrupt never came between two adjacent instructions: the emulator takes it only between "
               "translation blocks, as QEMU does without -accel tcg,one-insn-per-tb=on, and this run could not fail";
    }

} // namespace
