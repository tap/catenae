/// @file uart_main.cpp
/// Throwaway (docs/sketches/midi): the MPS2 or MPS3 board's first CMSDK APB UART as the MIDI
/// queue's producer (M6). Its receive interrupt reads each byte, parses it, translates each packet
/// into the MIDI 2.0 protocol, stamps it by the frame clock and pushes it; the main loop is the
/// audio side, which runs the voice's chain by `play` a buffer at a time and logs each packet its
/// handler is given. The bytes come from a file through QEMU's character device (`uart.sh`). At the
/// end the log is compared with the same bytes parsed and translated in the main loop, packet by
/// packet; nothing dropped, nothing late. It prints the interrupts taken, the most bytes one read,
/// the most packets the queue held and how often the UART's receive overrun bit was set.
///
/// Built with MIDI_UART_SMALL (the image `midi_uart_small`), the queue holds 4 and the main loop
/// drains it without `play`, as the second pull request's test does (M28), and waits between two
/// buffers, so the bytes the interrupt reads meanwhile fill it: those dropped are counted, and the
/// log is the expected packets less as many, in order.
///
/// The platform's startup has a vector table of the 16 core exceptions alone, so this program puts
/// a table of its own in RAM, the core's entries copied and the UART's receive interrupt added, and
/// points the vector table offset register at it.
///
/// Time under QEMU is the host's, so the stamps are not measured here: the counter the producer and
/// the audio side read is one the main loop advances a buffer at a time. What this checks is the
/// path: the interrupt, the queue between it and the main loop, and the order.
//
// Copyright 2026 Timothy Place

#include <array>
#include <cinttypes>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "catenae/gain.h"
#include "lfo_sweep.h"
#include "midi_stream.h"
#include "midi_sketch.h"

namespace {

// The first UART and its receive interrupt, by board (QEMU's hw/arm/mps2.c and mps2-tz.c).
#if defined(MIDI_BOARD_AN505)
constexpr std::uintptr_t k_uart   = 0x40200000u;
constexpr std::uint32_t  k_rx_irq = 32u;
#elif defined(MIDI_BOARD_AN547)
constexpr std::uintptr_t k_uart   = 0x49303000u;
constexpr std::uint32_t  k_rx_irq = 33u;
#else // AN386
constexpr std::uintptr_t k_uart   = 0x40004000u;
constexpr std::uint32_t  k_rx_irq = 0u;
#endif

/// The CMSDK APB UART's registers (Arm DDI 0479, the APB UART): data, state, control, interrupt
/// status and clear, baud divider.
struct uart_registers {
    std::uint32_t data;
    std::uint32_t state;
    std::uint32_t ctrl;
    std::uint32_t intstatus; ///< reads the status, a write of 1 clears
    std::uint32_t bauddiv;
};

constexpr std::uint32_t k_state_rx_full    = 2u;
constexpr std::uint32_t k_state_rx_overrun = 8u; ///< a byte came while the register was full; a write of 1 clears
constexpr std::uint32_t k_ctrl_rx_en    = 2u;
constexpr std::uint32_t k_ctrl_rx_int   = 8u;
constexpr std::uint32_t k_int_rx        = 2u;

volatile uart_registers& uart() noexcept {
    return *reinterpret_cast<volatile uart_registers*>(k_uart);
}

constexpr std::uintptr_t k_vtor = 0xE000ED08u;
constexpr std::uintptr_t k_iser = 0xE000E100u;

alignas(512) std::array<std::uintptr_t, 128> s_vectors{};

constexpr std::size_t k_frames = 64;
#if defined(MIDI_UART_SMALL)
constexpr std::size_t k_cap = 4;
#else
constexpr std::size_t k_cap = 128;
#endif

const sketch::byte_parser             s_parser{};
const sketch::translator              s_translator{};
const sketch::frame_clock             s_clock{sketch::frame_clock::from_spec({3125u, 6u, k_frames}).value()};
const sketch::midi_queue<k_cap>       s_q{};
sketch::byte_parser_state             s_parser_state{};
sketch::translator_state              s_translator_state{};
sketch::frame_clock_state             s_clock_state{};
sketch::midi_queue<k_cap>::state      s_queue{};
std::uint32_t                         s_now;   // the counter: the main loop's, read by the interrupt
std::uint32_t                         s_bytes; // the interrupt's count of bytes
std::uint32_t                         s_interrupts;    // the interrupt's count of its runs
std::uint32_t                         s_most_bytes;    // the most bytes one run read
std::uint32_t                         s_most_held;     // the most packets the queue held after a push
std::uint32_t                         s_overruns;      // runs that found the overrun bit set

using voice_gain = catenae::gain<float, 2>;
using voice_t    = decltype(voice_gain{catenae::gain_design<float>{1.0f, 32}} | example::lfo_filter);
voice_t                     s_voice = voice_gain{catenae::gain_design<float>{1.0f, 32}} | example::lfo_filter;
catenae::memory_of<voice_t> s_memory{};

std::array<sketch::packet, 256> s_log{};
std::size_t                     s_logged = 0;

} // namespace


extern "C" void midi_uart_rx_handler(void) {
    // Clear first, then drain: a byte that arrives after the last read raises the interrupt again.
    // Cleared after the drain instead, such a byte stays unread with nothing pending, and QEMU's
    // UART takes no more while its register is full.
    namespace cd = catenae::detail;
    uart().intstatus = k_int_rx;
    if ((uart().state & k_state_rx_overrun) != 0u) {
        cd::atomic_store_relaxed(s_overruns, cd::atomic_load_relaxed(s_overruns) + 1u);
        uart().state = k_state_rx_overrun;
    }
    std::uint32_t read = 0;
    while ((uart().state & k_state_rx_full) != 0u) {
        const auto b = static_cast<std::uint8_t>(uart().data);
        ++read;
        cd::atomic_store_relaxed(s_bytes, cd::atomic_load_relaxed(s_bytes) + 1u);
        s_parser.feed(s_parser_state, b, [](const sketch::packet& p) {
            s_translator.feed(s_translator_state, p, [](const sketch::packet& t) {
                const std::uint32_t at = s_clock.stamp(s_clock_state, cd::atomic_load_relaxed(s_now));
                s_q.push(s_queue, sketch::stamped{t, at});
                // What the queue holds now, read on the producer's side (its head is its own).
                const std::uint32_t held = cd::atomic_load_relaxed(s_queue.head) - cd::atomic_load_acquire(s_queue.tail);
                if (held > s_most_held) {
                    cd::atomic_store_relaxed(s_most_held, held);
                }
            });
        });
    }
    cd::atomic_store_relaxed(s_interrupts, cd::atomic_load_relaxed(s_interrupts) + 1u);
    if (read > s_most_bytes) {
        cd::atomic_store_relaxed(s_most_bytes, read);
    }
}


int main() {
    // A vector table in RAM: the core's 16 entries, then the UART's receive interrupt.
    const auto* core = reinterpret_cast<const std::uintptr_t*>(*reinterpret_cast<volatile std::uintptr_t*>(k_vtor));
    for (std::size_t i = 0; i < 16; ++i) {
        s_vectors[i] = core[i];
    }
    // The handler on the receive line and on the transmit line after it: QEMU before 9.1 (8.2.2 is
    // Ubuntu 24.04's, which CI installs) swaps the two on the AN505 and AN547 (its commit
    // 5a558be9), and the transmit interrupt is never enabled, so on a QEMU that is right the
    // second never fires.
    s_vectors[16 + k_rx_irq]      = reinterpret_cast<std::uintptr_t>(&midi_uart_rx_handler);
    s_vectors[16 + k_rx_irq + 1u] = reinterpret_cast<std::uintptr_t>(&midi_uart_rx_handler);
    *reinterpret_cast<volatile std::uintptr_t*>(k_vtor) = reinterpret_cast<std::uintptr_t>(s_vectors.data());
    __asm volatile("dsb\n\tisb" ::: "memory");

    s_voice.reset(s_memory.state);
    uart().bauddiv = 800u; // 25 MHz over 31,250 baud
    uart().ctrl    = k_ctrl_rx_en | k_ctrl_rx_int;
    for (const std::uint32_t irq : {k_rx_irq, k_rx_irq + 1u}) {
        reinterpret_cast<volatile std::uint32_t*>(k_iser)[irq / 32u] = 1u << (irq % 32u);
    }

    // What the bytes should give, parsed and translated here.
    std::array<sketch::packet, 256> want{};
    std::size_t                     wanted = 0;
    {
        sketch::byte_parser_state ps{};
        sketch::translator_state  ts{};
        for (const std::uint8_t b : midi_stream) {
            s_parser.feed(ps, b, [&](const sketch::packet& p) {
                s_translator.feed(ts, p, [&](const sketch::packet& t) { want[wanted++] = t; });
            });
        }
    }

    sketch::sources<k_cap>       src{&s_clock, &s_clock_state, {&s_queue}, 0u};
    std::array<float, k_frames * 2> in{};
    std::array<float, k_frames * 2> out{};
    std::array<float, k_frames>     cutoff{};
    cutoff.fill(0.1f);
    namespace cd          = catenae::detail;
    std::uint32_t buffers = 0;
    // Until every byte is read and every packet logged or dropped.
    while (buffers < 20000000u &&
           (cd::atomic_load_relaxed(s_bytes) < midi_stream.size() || s_logged + s_q.dropped(s_queue) < wanted)) {
        const std::uint32_t now = cd::atomic_load_relaxed(s_now);
#if defined(MIDI_UART_SMALL)
        // The second pull request's test: the queue drained on the main loop without the helper,
        // a buffer's begin and end on the clock around it, and a wait after it while bytes come.
        s_clock.begin(s_clock_state, now);
        while (const sketch::stamped* s = s_q.front(s_queue)) {
            if (s_logged < s_log.size()) {
                s_log[s_logged++] = s->what;
            }
            s_q.pop(s_queue);
        }
        s_clock.end(s_clock_state, static_cast<std::uint32_t>(k_frames));
        for (volatile std::uint32_t spin = 0; spin < 100000u; spin = spin + 1u) {
        }
#else
        sketch::play(s_voice, s_memory.state, s_memory.workspace, catenae::span<const float>(in), catenae::span<float>(out),
                     src, now,
                     [](const sketch::packet& p, std::size_t) {
                         if (s_logged < s_log.size()) {
                             s_log[s_logged++] = p;
                         }
                     },
                     catenae::control<example::lfo_filter_t, catenae::unit::frequency>(cutoff));
#endif
        catenae::detail::atomic_store_relaxed(s_now, now + static_cast<std::uint32_t>(k_frames * 3125u / 6u));
        ++buffers;
    }
    const std::uint32_t dropped = s_q.dropped(s_queue);
    // The log is the expected packets in order, less those dropped: each logged one found further
    // on in what was wanted, and as many skipped as dropped.
    std::size_t j       = 0;
    bool        ordered = s_logged + dropped == wanted;
    for (std::size_t i = 0; ordered && i < s_logged; ++i) {
        while (j < wanted && std::memcmp(&s_log[i], &want[j], sizeof(sketch::packet)) != 0) {
            ++j;
        }
        ordered = j < wanted;
        ++j;
    }
#if defined(MIDI_UART_SMALL)
    const bool ok = ordered && dropped > 0u && s_most_held == k_cap;
    const char* name = "midi_uart_small";
#else
    const bool ok = ordered && dropped == 0u && src.late == 0u;
    const char* name = "midi_uart";
#endif
    std::printf("%s: %" PRIu32 " bytes, %u packets of %u, %" PRIu32 " dropped, %" PRIu32 " late, %" PRIu32
                " buffers; %" PRIu32 " interrupts, at most %" PRIu32 " bytes in one, at most %" PRIu32
                " packets held of %u, %" PRIu32 " overruns: %s\n",
                name, cd::atomic_load_relaxed(s_bytes), static_cast<unsigned>(s_logged), static_cast<unsigned>(wanted),
                dropped, src.late, buffers, s_interrupts, s_most_bytes, s_most_held, static_cast<unsigned>(k_cap),
                s_overruns, ok ? "ok" : "FAIL");
    return ok ? 0 : 1;
}
