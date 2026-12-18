/// @file uart.cpp
/// @brief A UART's receive interrupt as the MIDI queue's producer, the main loop as the audio side:
/// the single-core deployment AOU-001 and AOU-022 describe (PLAN.md 6.3, 7.3). Built on the
/// bare-metal legs only, as two images of its own.
///
/// The board's first CMSDK APB UART is fed `midi_stream.bin` through QEMU's character device. Its
/// receive interrupt reads each byte, parses it, translates each packet into the MIDI 2.0
/// protocol, stamps it by the frame clock and pushes it. The main loop is the audio side. At the
/// end the log is compared with the same bytes parsed and translated on the main loop. The program
/// prints the interrupts taken, the most bytes one read, the most packets the queue held and the
/// overruns, and ends its line with "ok" or "FAIL".
///
/// The counter is the main loop's, advanced a buffer at a time, so each stamp is the first frame
/// of the buffer whose reading the interrupt read. `catenae_midi_uart` has a queue of 128 and
/// plays a voice, a ramped gain and the LFO example's filter, by `play` a buffer at a time, its
/// handler logging each packet and setting the gain at a note: nothing is dropped or late, every
/// packet is logged in order, each at frame 0 of the buffer after its stamp's. `catenae_midi_uart_small`
/// (`CATENAE_MIDI_UART_SMALL`) has a queue of 4, drains it without `play`, a buffer's `begin` and
/// `end` around the drain, waits before its first drain until the queue has dropped a packet and
/// longer after each buffer: the log is the expected packets in order with as many left out as
/// were dropped.
//
// Copyright 2026 Timothy Place

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>

#include "catenae/compiler.h"
#include "catenae/frame_clock.h"
#include "catenae/midi.h"
#include "midi_stream.h"
#if !defined(CATENAE_MIDI_UART_SMALL)
#include "catenae/gain.h"
#include "catenae/play.h"
#include "lfo_sweep.h"
#endif

namespace {

    // The first UART and its receive interrupt, by board: Arm's AN386, AN505 and AN547, which
    // QEMU's hw/arm/mps2.c and mps2-tz.c follow.
#if defined(CATENAE_MIDI_BOARD_AN505)
    constexpr std::uintptr_t k_uart   = 0x40200000u;
    constexpr std::uint32_t  k_rx_irq = 32u;
#elif defined(CATENAE_MIDI_BOARD_AN547)
    constexpr std::uintptr_t k_uart   = 0x49303000u;
    constexpr std::uint32_t  k_rx_irq = 33u;
#else // AN386
    constexpr std::uintptr_t k_uart   = 0x40004000u;
    constexpr std::uint32_t  k_rx_irq = 0u;
#endif

    /// The CMSDK APB UART's registers (Arm DDI 0479): data, state, control, interrupt status and
    /// clear, baud divider.
    struct uart_registers {
        std::uint32_t data;
        std::uint32_t state;
        std::uint32_t ctrl;
        std::uint32_t intstatus; ///< reads the status; a write of 1 clears
        std::uint32_t bauddiv;
    };

    constexpr std::uint32_t k_state_rx_full    = 2u;
    constexpr std::uint32_t k_state_rx_overrun = 8u; ///< a byte came while the buffer was full; a write of 1 clears
    constexpr std::uint32_t k_ctrl_rx_enable   = 2u;
    constexpr std::uint32_t k_ctrl_rx_int      = 8u;
    constexpr std::uint32_t k_int_rx           = 2u;

    volatile uart_registers& uart() noexcept {
        return *reinterpret_cast<volatile uart_registers*>(k_uart);
    }

    constexpr std::uintptr_t k_vtor = 0xE000ED08u; // the vector table offset register
    constexpr std::uintptr_t k_iser = 0xE000E100u; // the NVIC's interrupt set-enable registers

    alignas(512) std::array<std::uintptr_t, 128> s_vectors{};

    constexpr std::uint32_t k_frames = 64u;    // a buffer's frames
    constexpr std::uint32_t k_ticks  = 33334u; // a buffer's ticks at 3125 in 6: 64.0013 frames
#if defined(CATENAE_MIDI_UART_SMALL)
    constexpr std::size_t   k_capacity = 4;
    constexpr std::uint32_t k_wait     = 100000u; // long enough that the queue fills
    const char* const       k_name     = "catenae_midi_uart_small";
#else
    constexpr std::size_t   k_capacity = 128;
    constexpr std::uint32_t k_wait     = 1000u;
    const char* const       k_name     = "catenae_midi_uart";
#endif

    using queue_t = catenae::midi_queue<k_capacity>;

    constexpr catenae::frame_clock k_clock = catenae::frame_clock::from_spec({3125u, 6u, k_frames}).value();

    catenae::byte_parser_state s_parser{};
    catenae::translator_state  s_translator{};
    catenae::frame_clock_state s_clock{};
    CATENAE_CONSTINIT queue_t::state s_queue{};
    std::uint32_t                    s_now;        // the counter: the main loop advances it, the interrupt reads it
    std::uint32_t                    s_bytes;      // the interrupt's count of bytes read
    std::uint32_t                    s_interrupts; // the interrupt's count of its runs
    std::uint32_t                    s_most_bytes; // the most bytes one run read
    std::uint32_t                    s_most_held;  // the most packets the queue held after a push
    std::uint32_t                    s_overruns;   // runs that found the overrun bit set

    /// The packet stamped and pushed, and what the queue holds then, read on the producer's side.
    void push(const catenae::packet& p) noexcept {
        const std::uint32_t at = k_clock.stamp(s_clock, catenae::detail::atomic_load_relaxed(s_now));
        static_cast<void>(queue_t{}.push(s_queue, catenae::stamped{p, at})); // a full queue counts it
        const std::uint32_t held =
            catenae::detail::atomic_load_relaxed(s_queue.head) - catenae::detail::atomic_load_acquire(s_queue.tail);
        if (held > s_most_held) {
            catenae::detail::atomic_store_relaxed(s_most_held, held);
        }
    }

    /// Adds one to a word only the interrupt writes.
    void count(std::uint32_t& word) noexcept {
        catenae::detail::atomic_store_relaxed(word, catenae::detail::atomic_load_relaxed(word) + 1u);
    }

} // namespace


extern "C" void catenae_midi_uart_handler(void);


extern "C" void catenae_midi_uart_handler(void) {
    // Clear first, then read while a byte is there: QEMU's model takes the next byte once the data
    // register is read, so a clear after the read could clear the next byte's interrupt, and a byte
    // arriving between a read and a clear would be lost the same way on the hardware.
    uart().intstatus = k_int_rx;
    if ((uart().state & k_state_rx_overrun) != 0u) {
        count(s_overruns);
        uart().state = k_state_rx_overrun;
    }
    std::uint32_t read = 0;
    while ((uart().state & k_state_rx_full) != 0u) {
        const auto byte = static_cast<std::uint8_t>(uart().data);
        ++read;
        count(s_bytes);
        catenae::byte_parser{}.feed(
            s_parser, byte, [](const catenae::packet& p) { catenae::translator{}.feed(s_translator, p, push); });
    }
    count(s_interrupts);
    if (read > s_most_bytes) {
        catenae::detail::atomic_store_relaxed(s_most_bytes, read);
    }
}


namespace {

    /// The vector table in RAM: the core's 16 entries, then the handler on the receive line and
    /// the transmit line after it. QEMU before 9.1.0 and 8.2.7 (8.2.2 is Ubuntu 24.04's, which CI
    /// installs) swaps the two on the AN505 and AN547 (its commit 5a558be9); the transmit
    /// interrupt is never enabled, so on a QEMU that is right the second never fires.
    void install() noexcept {
        const auto* core = reinterpret_cast<const std::uintptr_t*>(*reinterpret_cast<volatile std::uintptr_t*>(k_vtor));
        for (std::size_t i = 0; i < 16u; ++i) {
            s_vectors[i] = core[i];
        }
        s_vectors[16u + k_rx_irq]      = reinterpret_cast<std::uintptr_t>(&catenae_midi_uart_handler);
        s_vectors[16u + k_rx_irq + 1u] = reinterpret_cast<std::uintptr_t>(&catenae_midi_uart_handler);
        *reinterpret_cast<volatile std::uintptr_t*>(k_vtor) = reinterpret_cast<std::uintptr_t>(s_vectors.data());
        __asm volatile("dsb\n\tisb" ::: "memory");
        uart().bauddiv = 800u; // 25 MHz over 31,250 baud; QEMU's model ignores it
        uart().ctrl    = k_ctrl_rx_enable | k_ctrl_rx_int;
        for (const std::uint32_t irq : {k_rx_irq, k_rx_irq + 1u}) {
            reinterpret_cast<volatile std::uint32_t*>(k_iser)[irq / 32u] = 1u << (irq % 32u);
        }
    }

    /// What the bytes should give, parsed and translated on the main loop.
    struct expected_packets {
        std::array<catenae::packet, 128> packets;
        std::size_t                      count;
    };

    expected_packets expected() noexcept {
        expected_packets           want{};
        catenae::byte_parser_state ps{};
        catenae::translator_state  ts{};
        for (const std::uint8_t b : midi_stream) {
            catenae::byte_parser{}.feed(ps, b, [&](const catenae::packet& p) {
                catenae::translator{}.feed(ts, p, [&](const catenae::packet& t) {
                    if (want.count < want.packets.size()) {
                        want.packets[want.count] = t;
                        ++want.count;
                    }
                });
            });
        }
        return want;
    }

    bool same(const catenae::packet& a, const catenae::packet& b) noexcept {
        return a.words == b.words;
    }

    /// The log, in order, against what was wanted: each logged packet found further on, as many
    /// skipped as were dropped.
    bool in_order(const std::array<catenae::stamped, 128>& log, std::size_t logged, const expected_packets& want,
                  std::uint32_t dropped) noexcept {
        if (logged + dropped != want.count) {
            return false;
        }
        std::size_t j = 0;
        for (std::size_t i = 0; i < logged; ++i) {
            while (j < want.count && !same(log[i].what, want.packets[j])) {
                ++j;
            }
            if (j == want.count) {
                return false;
            }
            ++j;
        }
        return true;
    }

#if !defined(CATENAE_MIDI_UART_SMALL)
    using voice_gain = catenae::gain<float, 2>;
    using voice_t    = decltype(voice_gain{catenae::gain_design<float>{0.0f, 32}} | example::lfo_filter);

    voice_t                     s_voice = voice_gain{catenae::gain_design<float>{0.0f, 32}} | example::lfo_filter;
    catenae::memory_of<voice_t> s_memory;

    /// What the handler was given: each packet, stamped with the absolute frame `play` gave it.
    struct voice_log {
        std::array<catenae::stamped, 128>* log;
        std::size_t*                       logged;
        std::uint32_t                      first; ///< the buffer's first frame
        std::uint32_t                      notes; ///< Note Ons that opened the gain
        bool                               open;  ///< the gain's last note a Note On
    };

    /// A Note On opens the voice's gain and a Note Off closes it, from the packet's frame on;
    /// each packet is logged at its frame.
    void handle(voice_log& v, const catenae::packet& p, std::size_t frame) noexcept {
        if (*v.logged < v.log->size()) {
            (*v.log)[*v.logged] = catenae::stamped{p, v.first + static_cast<std::uint32_t>(frame)};
            ++*v.logged;
        }
        const bool          voice  = (p.words[0] >> 28u) == 4u; // the MIDI 2.0 channel voice messages
        const std::uint32_t status = (p.words[0] >> 20u) & 0xFu;
        if (voice && (status == 0x9u || status == 0x8u)) {
            const float level = status == 0x9u ? 1.0f : 0.0f;
            v.notes += status == 0x9u ? 1u : 0u;
            v.open = status == 0x9u;
            catenae::apply_design<voice_gain>(s_voice, catenae::gain_design<float>{level, 32});
        }
    }
#endif

    /// Each stamp the first frame of a buffer, never below the one before.
    bool stamps_whole(const std::array<catenae::stamped, 128>& log, std::size_t logged) noexcept {
        std::uint32_t last = 0;
        for (std::size_t i = 0; i < logged; ++i) {
            if (log[i].stamp % k_frames != 0u || log[i].stamp < last) {
                return false;
            }
            last = log[i].stamp;
        }
        return true;
    }

} // namespace


int main() {
    install();
    const expected_packets            want = expected();
    std::array<catenae::stamped, 128> log{};
    std::size_t                       logged  = 0;
    std::uint32_t                     buffers = 0;
    const queue_t                     q{};
#if !defined(CATENAE_MIDI_UART_SMALL)
    s_voice.reset(s_memory.state);
    catenae::sources<k_capacity>     src{&k_clock, &s_clock, {&s_queue}, 0u};
    std::array<float, k_frames * 2u> in{};
    std::array<float, k_frames * 2u> out{};
    std::array<float, k_frames>      cutoff{};
    in.fill(0.25f);
    cutoff.fill(0.1f);
    voice_log voice{&log, &logged, 0u, 0u, false};
    bool      sounded = false; // a frame of the voice's output not 0
    // A buffer that ended with the gain open, its Note On at frame 0 and its ramp 32 frames: the
    // voice sounds in it. QEMU under load can hand every byte over in one interrupt, every Note On
    // and Note Off then landing at frame 0 of one buffer, and the voice is then rightly silent.
    bool opened = false;
#endif
    // Until every byte is read and every packet logged or dropped.
    while (buffers < 1000000u
           && (catenae::detail::atomic_load_relaxed(s_bytes) < midi_stream.size()
               || logged + q.dropped(s_queue) < want.count)) {
        const std::uint32_t now = catenae::detail::atomic_load_relaxed(s_now);
#if defined(CATENAE_MIDI_UART_SMALL)
        // Before the first drain, until the queue has dropped a packet or every byte is read: how
        // many bytes QEMU hands the UART during a wait depends on the host's load, so a wait alone
        // does not make the queue overflow.
        while (buffers == 0u && q.dropped(s_queue) == 0u
               && catenae::detail::atomic_load_relaxed(s_bytes) < midi_stream.size()) {
        }
        k_clock.begin(s_clock, now);
        for (const catenae::stamped* s = q.front(s_queue); s != nullptr; s = q.front(s_queue)) {
            if (logged < log.size()) {
                log[logged] = *s;
                ++logged;
            }
            q.pop(s_queue);
        }
        k_clock.end(s_clock, k_frames);
#else
        voice.first = buffers * k_frames;
        catenae::play(
            s_voice, s_memory, in, out, src, now,
            [&](const catenae::packet& p, std::size_t frame) { handle(voice, p, frame); },
            catenae::control<example::lfo_filter_t, catenae::unit::frequency>(cutoff));
        for (const float v : out) {
            sounded = sounded || v > 0.0f || v < 0.0f;
        }
        opened = opened || voice.open;
#endif
        // A wait while bytes come: QEMU hands the UART a byte between the guest's instructions, so
        // a loop with nothing in it would publish its buffers before the first arrived.
        for (volatile std::uint32_t spin = 0; spin < k_wait; spin = spin + 1u) {
        }
        catenae::detail::atomic_store_relaxed(s_now, now + k_ticks);
        ++buffers;
    }
    const std::uint32_t dropped = q.dropped(s_queue);
    const bool          ordered = in_order(log, logged, want, dropped);
#if defined(CATENAE_MIDI_UART_SMALL)
    const std::uint32_t late = 0u;
    const bool          ok =
        ordered && dropped > 0u && s_most_held == k_capacity && stamps_whole(log, logged) && s_overruns == 0u;
#else
    // Each packet logged at frame 0 of a buffer, so at its stamp plus a buffer: none late.
    const std::uint32_t late = src.late;
    const bool          ok   = ordered && dropped == 0u && late == 0u && stamps_whole(log, logged) && voice.notes > 0u
                    && sounded == opened && s_overruns == 0u;
#endif
    std::printf("%s: %" PRIu32 " bytes, %u packets of %u, %" PRIu32 " dropped, %" PRIu32 " late, %" PRIu32
                " buffers; %" PRIu32 " interrupts, at most %" PRIu32 " bytes in one, at most %" PRIu32
                " packets held of %u, %" PRIu32 " overruns: %s\n",
                k_name, s_bytes, static_cast<unsigned>(logged), static_cast<unsigned>(want.count), dropped, late,
                buffers, s_interrupts, s_most_bytes, s_most_held, static_cast<unsigned>(k_capacity), s_overruns,
                ok ? "ok" : "FAIL");
    return ok ? 0 : 1;
}
