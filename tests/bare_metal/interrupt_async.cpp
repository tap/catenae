/// @file interrupt_async.cpp
/// @brief A timer interrupt as the asynchronous converter's producer, the main loop as its
/// consumer: the single-core deployment AOU-001 describes (PLAN.md 6.3, 7.3). Built into the
/// converter's battery on the bare-metal legs only.
//
// Copyright 2026 Timothy Place

#include <array>
#include <cstddef>
#include <cstdint>

#include <gtest/gtest.h>

#include "catenae/async.h"
#include "catenae/compiler.h"

namespace {

    using link_t = catenae::async<float, 2, 256, 48, 16, catenae::async_fast>; // pulls of up to 24

    constexpr std::uint32_t k_ticks = 400; // the interrupts the test waits for

    CATENAE_CONSTINIT link_t::state s_link{};
    std::uint32_t                   s_ticks; // the interrupt's count: a word of its own
    std::uint32_t                   s_frame; // the next frame's number: the interrupt's only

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

} // namespace


/// The timer's interrupt: 16 frames of a ramp pushed each tick, the right channel the left's
/// negative.
extern "C" void SysTick_Handler(void);


extern "C" void SysTick_Handler(void) { // the vector's name, which the startup declares weak
    const std::uint32_t done = catenae::detail::atomic_load_relaxed(s_ticks);
    if (done >= k_ticks) {
        return; // a tick pending when the last one stopped the timer
    }
    const std::uint32_t       tick = done + 1u;
    std::array<float, 16 * 2> block{};
    for (std::size_t i = 0; i < 16; ++i) {
        block[2 * i]     = static_cast<float>(++s_frame);
        block[2 * i + 1] = -block[2 * i];
    }
    static_cast<void>(link_t{}.push(s_link, catenae::span<const float>(block))); // an overrun drops the newest
    catenae::detail::atomic_store_release(s_ticks, tick);
    if (tick == k_ticks) {
        systick().ctrl = 0u; // the last tick: stop the timer
    }
}


namespace {

    // The two threads with an interrupt for the producer: no frame torn, and between the
    // converter's own starts and resyncs the ramp rises by about a frame a frame.
    // @relation(CAT-ASYNC-005, scope=function)
    TEST(interrupt_async, ATimerIsTheProducer) {
        std::array<float, 24 * 2> out{};
        float                     last   = 0.0f;
        std::uint32_t             real   = 0;
        std::uint32_t             since  = 0;
        std::uint32_t             torn   = 0;
        std::uint32_t             broken = 0;
        std::uint32_t             events = 0;
        const auto                drain  = [&] {
            const std::size_t           got = link_t{}.pull(s_link, catenae::span<float>(out));
            const catenae::async_report r   = link_t{}.report(s_link);
            const std::uint32_t         now = r.underruns + r.resyncs;
            if (now != events || got < 24) {
                events = now;
                since  = 0;
            }
            for (std::size_t i = 0; i < got; ++i) {
                torn += out[2 * i + 1] < -out[2 * i] || out[2 * i + 1] > -out[2 * i] ? 1u : 0u;
                if (since > 64 + 32) { // past the fade-in and the bank's window
                    const float rise = out[2 * i] - last;
                    broken += rise < 0.5f || rise > 1.5f ? 1u : 0u;
                }
                last = out[2 * i];
                ++since;
            }
            real += static_cast<std::uint32_t>(got);
        };

        systick().ctrl = 0u;
        systick().load = 9999u; // a tick every 10,000 processor clocks
        systick().val  = 0u;
        systick().ctrl = k_enable | k_interrupt | k_core;
        while (catenae::detail::atomic_load_acquire(s_ticks) < k_ticks) {
            drain();
        }
        drain();
        EXPECT_GT(real, 0u);
        EXPECT_EQ(torn, 0u);
        EXPECT_EQ(broken, 0u);
    }

} // namespace
