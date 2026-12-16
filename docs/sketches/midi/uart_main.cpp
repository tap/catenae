/// @file uart_main.cpp
/// Throwaway (docs/sketches/midi): the MPS2 or MPS3 board's first CMSDK APB UART as the MIDI
/// queue's producer (M6). Its receive interrupt reads each byte, parses it, translates each packet
/// into the MIDI 2.0 protocol, stamps it by the frame clock and pushes it; the main loop is the
/// audio side, which runs the voice's chain by `play` a buffer at a time and logs each packet its
/// handler is given. The bytes come from a file through QEMU's character device (`uart.sh`). At the
/// end the log is compared with the same bytes parsed and translated in the main loop, packet by
/// packet; nothing dropped, nothing late.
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

constexpr std::uint32_t k_state_rx_full = 2u;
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
constexpr std::size_t k_cap    = 128;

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
    uart().intstatus = k_int_rx;
    while ((uart().state & k_state_rx_full) != 0u) {
        const auto b = static_cast<std::uint8_t>(uart().data);
        catenae::detail::atomic_store_relaxed(s_bytes, catenae::detail::atomic_load_relaxed(s_bytes) + 1u);
        s_parser.feed(s_parser_state, b, [](const sketch::packet& p) {
            s_translator.feed(s_translator_state, p, [](const sketch::packet& t) {
                const std::uint32_t at = s_clock.stamp(s_clock_state, catenae::detail::atomic_load_relaxed(s_now));
                s_q.push(s_queue, sketch::stamped{t, at});
            });
        });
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
    std::uint32_t buffers = 0;
    while (buffers < 20000000u && (s_logged < wanted || catenae::detail::atomic_load_relaxed(s_bytes) < midi_stream.size())) {
        const std::uint32_t now = catenae::detail::atomic_load_relaxed(s_now);
        sketch::play(s_voice, s_memory.state, s_memory.workspace, catenae::span<const float>(in), catenae::span<float>(out),
                     src, now,
                     [](const sketch::packet& p, std::size_t) {
                         if (s_logged < s_log.size()) {
                             s_log[s_logged++] = p;
                         }
                     },
                     catenae::control<example::lfo_filter_t, catenae::unit::frequency>(cutoff));
        catenae::detail::atomic_store_relaxed(s_now, now + static_cast<std::uint32_t>(k_frames * 3125u / 6u));
        ++buffers;
    }
    bool equal = s_logged == wanted;
    for (std::size_t i = 0; equal && i < wanted; ++i) {
        equal = std::memcmp(&s_log[i], &want[i], sizeof(sketch::packet)) == 0;
    }
    const std::uint32_t dropped = s_q.dropped(s_queue);
    const bool          ok      = equal && dropped == 0u && src.late == 0u;
    std::printf("midi_uart: %" PRIu32 " bytes, %u packets of %u, %" PRIu32 " dropped, %" PRIu32 " late, %" PRIu32
                " buffers: %s\n",
                catenae::detail::atomic_load_relaxed(s_bytes), static_cast<unsigned>(s_logged), static_cast<unsigned>(wanted),
                dropped, src.late, buffers, ok ? "ok" : "FAIL");
    return ok ? 0 : 1;
}
