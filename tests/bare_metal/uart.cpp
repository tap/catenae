/// @file uart.cpp
/// @brief A UART's receive interrupt as the MIDI queue's producer and the main loop as the audio
/// side, on one core, the frame clock's counter a timer of the board (PLAN.md 6.3, 7.3). Built on
/// the bare-metal legs only, as two images of its own, each one GoogleTest test.
///
/// The board's first CMSDK APB UART is fed `midi_stream.bin` through QEMU's character device. Its
/// receive interrupt reads each byte, parses it, translates each packet into the MIDI 2.0
/// protocol, stamps it by the frame clock with the counter's reading then and pushes it. It keeps
/// a record of its own beside the queue: each packet's stamp, and whether the push kept it. The
/// counter is SysTick, the core's timer, running free on the processor clock with no interrupt of
/// its own, its 24 bits counted up and widened to 32 where they are read. The main loop is the
/// audio side. It reads the same counter as each buffer begins, and begins the next when the
/// counter has moved a buffer's ticks, so a stamp falls anywhere within a buffer. In the image
/// that plays, the UART receives once the first buffer has run, since a stamp before the clock's
/// first buffer is 0 whatever the reading.
///
/// Under QEMU the counter and the bytes move at the host's pace: in one run each byte has an
/// interrupt of its own and several come in a buffer, in the next hundreds come in one interrupt
/// and a buffer overruns its ticks. Nothing asked below depends on the pace.
///
/// `catenae_midi_uart` has a queue of 128 and plays a voice, a ramped gain and the LFO example's
/// filter, by `play` a buffer at a time, its handler logging each packet with the frame it was
/// handed at and setting the gain at a note. The interrupt records, with each stamp, the reading
/// it was made of and the buffer it was reckoned from, and the main loop the reading each buffer
/// began at. The image asks that the log is the stream's packets, whole and in order, none
/// dropped; that each stamp is the frame of its reading, by a comparison of two products and no
/// call of the clock; that each packet was handed over at its stamp plus the latency exactly, or
/// later than that, at the frame the call had reached, and counted late; that a packet is late
/// only for cause, its reading an old one or the packet ahead of it handed over after its frame;
/// that the packets handed over late are as many as `sources::late`; that when a packet is handed
/// over the chain has written the call's frames before the packet's and not the packet's own,
/// which the handler reads in the caller's output, filled before each call with a value the voice
/// never gives; that at least one packet was on its frame within a buffer; and that the voice's
/// first frame that is not silent is the frame of the first Note On left open, and each whole
/// buffer after the last Note On sounds. One packet in eight is stamped with a reading 2^30 ticks
/// old, as a producer held that long would give, so that late packets and readings behind the
/// latest buffer are in every run; and the first packet, which is on its frame at any pace, is
/// stamped a frame later where its frame would be a buffer's first, so that a packet on its
/// frame within a buffer is in every run too.
///
/// `catenae_midi_uart_small` (`CATENAE_MIDI_UART_SMALL`) has a queue of 4 and drains it without
/// `play`, a buffer's `begin` and `end` around the drain. It waits before its first drain until
/// the queue has dropped a packet, and long after each buffer. It asks that what it drained is
/// exactly the packets the interrupt's pushes kept, in order, each with its stamp; that the pushes
/// that kept none are as many as `dropped`; and that the first four packets were kept and the
/// fifth was the first dropped, the queue being full of the stream's first four then.
//
// Copyright 2026 Timothy Place

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>

#include <gtest/gtest.h>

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

    /// The SysTick block of an Armv7-M or Armv8-M core (the Architecture Reference Manual's
    /// B3.3 and D1.2): control and status, reload value, current value.
    struct systick_registers {
        std::uint32_t ctrl;
        std::uint32_t load;
        std::uint32_t val;
    };

    constexpr std::uintptr_t k_systick = 0xE000E010u;
    constexpr std::uint32_t  k_enable  = 1u;          // count
    constexpr std::uint32_t  k_core    = 4u;          // count the processor clock
    constexpr std::uint32_t  k_turn    = 0x01000000u; // the counter's 24 bits

    volatile systick_registers& systick() noexcept {
        return *reinterpret_cast<volatile systick_registers*>(k_systick);
    }

    constexpr std::uintptr_t k_vtor = 0xE000ED08u; // the vector table offset register
    constexpr std::uintptr_t k_iser = 0xE000E100u; // the NVIC's interrupt set-enable registers

    alignas(512) std::array<std::uintptr_t, 128> s_vectors{};

    constexpr std::uint32_t k_numerator   = 3125u; // the clock's ratio: ticks in
    constexpr std::uint32_t k_denominator = 6u;    // this many frames
    constexpr std::uint32_t k_frames      = 64u;   // a buffer's frames, and the clock's latency
    constexpr std::size_t   k_most        = 128;   // the most packets a record or a log holds
#if defined(CATENAE_MIDI_UART_SMALL)
    constexpr std::size_t   k_capacity = 4;
    constexpr std::uint32_t k_wait     = 100000u; // long enough that the queue fills
    const char* const       k_name     = "catenae_midi_uart_small";
#else
    constexpr std::size_t k_capacity = 128;
    // A buffer's ticks at 3125 in 6, the AN386's 25 MHz at 48 kHz: 64.0013 frames. QEMU's AN505
    // and AN547 count 20 and 32 MHz, the same ratio at another rate, which nothing here hears.
    constexpr std::uint32_t k_ticks       = 33334u;
    constexpr std::uint32_t k_stale       = 0x40000000u; // how old a reading one packet in eight is stamped with
    constexpr std::uint32_t k_frame_ticks = 521u;        // a frame's ticks, rounded up
    constexpr std::uint32_t k_tail        = 2u;          // whole buffers run after the last packet
    constexpr float         k_unwritten   = 8.0f;        // what a frame the chain has not written holds
    const char* const       k_name        = "catenae_midi_uart";

    static_assert(static_cast<std::uint64_t>(k_ticks) * k_denominator
                      >= static_cast<std::uint64_t>(k_frames) * k_numerator,
                  "a buffer's ticks are its frames or more, so a reading taken a buffer's ticks after a buffer "
                  "began is stamped at or after the next buffer's first frame");
#endif

    using queue_t = catenae::midi_queue<k_capacity>;

    constexpr catenae::frame_clock k_clock =
        catenae::frame_clock::from_spec({k_numerator, k_denominator, k_frames}).value();

    /// What the interrupt did with a packet, its own record beside the queue: the stamp it gave
    /// and whether the push kept it.
    struct pushed {
        std::uint32_t stamp;
        bool          kept;
    };

    catenae::byte_parser_state s_parser{};
    catenae::translator_state  s_translator{};
    catenae::frame_clock_state s_clock{};
    CATENAE_CONSTINIT queue_t::state s_queue{};
    std::array<pushed, k_most>       s_pushed;     // the interrupt's record of each packet
    std::uint32_t                    s_made;       // the packets the interrupt made
    std::uint32_t                    s_turns;      // the counter's whole turns, times 2^24
    std::uint32_t                    s_raw;        // the counter's 24 bits when last read
    std::uint32_t                    s_bytes;      // the interrupt's count of bytes read
    std::uint32_t                    s_interrupts; // the interrupt's count of its runs
    std::uint32_t                    s_most_bytes; // the most bytes one run read
    std::uint32_t                    s_most_held;  // the most packets the queue held after a push
    std::uint32_t                    s_overruns;   // runs that found the overrun bit set

#if !defined(CATENAE_MIDI_UART_SMALL)
    /// What a stamp was made of, the interrupt's record: the reading, the buffer the clock
    /// reckoned it from, counted from 0, and the reading that buffer began at.
    struct reckoned {
        std::uint32_t reading;
        std::uint32_t buffer;
        std::uint32_t began;
    };

    std::array<reckoned, k_most> s_reckoned; // the interrupt's record of each stamp
    // The reading each of the last two buffers began at, by the buffer's parity. The main loop
    // writes a buffer's before it publishes the buffer, so the one the interrupt finds latest, and
    // the one before it where the interrupt falls between the write and the publishing, is whole.
    std::array<std::uint32_t, 2> s_began;
#endif

    /// The counter, read where no interrupt can come between: in the interrupt, or with interrupts
    /// masked. SysTick counts down through 24 bits; it is counted up here, and a turn is added
    /// when a reading is below the one before. Two readings more than a turn apart, 0.5 s to 0.8 s
    /// of the host by the board, lose the turns between, and the counter is then behind the host
    /// by them: it is still one counter, which is all the clock asks of it.
    std::uint32_t read_counter() noexcept {
        const std::uint32_t raw = (k_turn - 1u) - (systick().val & (k_turn - 1u));
        if (raw < s_raw) {
            s_turns += k_turn;
        }
        s_raw = raw;
        return s_turns + raw;
    }

    /// The counter, read on the main loop.
    std::uint32_t counter() noexcept {
        __asm volatile("cpsid i" ::: "memory");
        const std::uint32_t ticks = read_counter();
        __asm volatile("cpsie i" ::: "memory");
        return ticks;
    }

    /// The packet stamped with the counter's reading and pushed, the stamp and the push's answer
    /// recorded, and what the queue holds then, read on the producer's side.
    void push(const catenae::packet& p) noexcept {
        const std::uint32_t made    = catenae::detail::atomic_load_relaxed(s_made);
        std::uint32_t       reading = read_counter();
#if !defined(CATENAE_MIDI_UART_SMALL)
        if (made % 8u == 7u) {
            reading -= k_stale; // a producer held 2^30 ticks between its reading and its push
        }
#endif
        std::uint32_t at = k_clock.stamp(s_clock, reading);
#if !defined(CATENAE_MIDI_UART_SMALL)
        if (made == 0u && at % k_frames == 0u) {
            // The first packet is on its frame at any pace: nothing is ahead of it in the queue, and
            // its frame is not before its buffer's first. Where that frame would be a buffer's first
            // its reading is taken a frame later, so every run has a packet within a buffer.
            reading += k_frame_ticks;
            at = k_clock.stamp(s_clock, reading);
        }
        if (made < s_reckoned.size()) {
            // The latest buffer here is the one `stamp` found: the main loop, which publishes, does
            // not run under this interrupt.
            const std::uint32_t buffer = catenae::detail::atomic_load_acquire(s_clock.published) - 1u;
            s_reckoned[made] = reckoned{reading, buffer, catenae::detail::atomic_load_relaxed(s_began[buffer & 1u])};
        }
#endif
        const bool kept = queue_t{}.push(s_queue, catenae::stamped{p, at}); // a full queue counts it
        if (made < s_pushed.size()) {
            s_pushed[made] = pushed{at, kept};
        }
        catenae::detail::atomic_store_relaxed(s_made, made + 1u);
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
    // The overrun bit is read for a board: QEMU's model of the UART holds a byte back until the
    // data register is read, so under it the bit is never set and this count cannot leave 0.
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

    /// The counter started, then the vector table in RAM: the core's 16 entries, then the handler
    /// on the receive line and the transmit line after it. QEMU before 9.1.0 and 8.2.7 (8.2.2 is
    /// Ubuntu 24.04's, which CI installs) swaps the two on the AN505 and AN547 (its commit
    /// 5a558be9); the transmit interrupt is never enabled, so on a QEMU that is right the second
    /// never fires. The UART does not receive until `listen`.
    void install() noexcept {
        systick().ctrl   = 0u;
        systick().load   = k_turn - 1u;
        systick().val    = 0u;
        systick().ctrl   = k_enable | k_core; // no interrupt of its own
        s_raw            = (k_turn - 1u) - (systick().val & (k_turn - 1u));
        const auto* core = reinterpret_cast<const std::uintptr_t*>(*reinterpret_cast<volatile std::uintptr_t*>(k_vtor));
        for (std::size_t i = 0; i < 16u; ++i) {
            s_vectors[i] = core[i];
        }
        s_vectors[16u + k_rx_irq]      = reinterpret_cast<std::uintptr_t>(&catenae_midi_uart_handler);
        s_vectors[16u + k_rx_irq + 1u] = reinterpret_cast<std::uintptr_t>(&catenae_midi_uart_handler);
        *reinterpret_cast<volatile std::uintptr_t*>(k_vtor) = reinterpret_cast<std::uintptr_t>(s_vectors.data());
        __asm volatile("dsb\n\tisb" ::: "memory");
        uart().bauddiv = 800u; // 25 MHz over 31,250 baud; QEMU's model ignores it
        for (const std::uint32_t irq : {k_rx_irq, k_rx_irq + 1u}) {
            reinterpret_cast<volatile std::uint32_t*>(k_iser)[irq / 32u] = 1u << (irq % 32u);
        }
    }

    /// The UART receives from here on, its interrupt enabled: QEMU hands it no byte before.
    void listen() noexcept {
        uart().ctrl = k_ctrl_rx_enable | k_ctrl_rx_int;
    }

    /// What the bytes should give, parsed and translated on the main loop.
    struct expected_packets {
        std::array<catenae::packet, k_most> packets;
        std::size_t                         count;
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

    /// The packets the interrupt made, as many as its record holds: read once it is quiet.
    std::size_t made() noexcept {
        const std::size_t n = catenae::detail::atomic_load_relaxed(s_made);
        return n < s_pushed.size() ? n : s_pushed.size();
    }

#if defined(CATENAE_MIDI_UART_SMALL)

    // A push into a full queue under a real interrupt: what was held is taken as it was, and the
    // packet that arrives is the one counted and not kept.
    // @relation(CAT-QUEUE-002, scope=function)
    TEST(midi_uart, AFullQueueKeepsWhatItHoldsAndCountsWhatArrives) {
        install();
        listen();
        const expected_packets               want = expected();
        std::array<catenae::stamped, k_most> log{};
        std::size_t                          logged  = 0;
        std::uint32_t                        buffers = 0;
        const queue_t                        q{};
        // Until every byte is read and every packet logged or dropped.
        while (buffers < 100000u
               && (catenae::detail::atomic_load_relaxed(s_bytes) < midi_stream.size()
                   || logged + q.dropped(s_queue) < want.count)) {
            // Before the first drain, until the queue has dropped a packet or every byte is read: how
            // many bytes QEMU hands the UART during a wait depends on the host's load, so a wait alone
            // does not make the queue overflow.
            while (buffers == 0u && q.dropped(s_queue) == 0u
                   && catenae::detail::atomic_load_relaxed(s_bytes) < midi_stream.size()) {
            }
            k_clock.begin(s_clock, counter());
            for (const catenae::stamped* s = q.front(s_queue); s != nullptr; s = q.front(s_queue)) {
                if (logged < log.size()) {
                    log[logged] = *s;
                    ++logged;
                }
                q.pop(s_queue);
            }
            k_clock.end(s_clock, k_frames);
            // A wait while bytes come, so that the queue fills again.
            for (volatile std::uint32_t spin = 0; spin < k_wait; spin = spin + 1u) {
            }
            ++buffers;
        }
        const std::uint32_t dropped = q.dropped(s_queue);
        // The log against the interrupt's record: the packets its pushes kept, in order, each with
        // the stamp it was pushed with; and the first push that kept none.
        const std::size_t n         = made();
        std::size_t       kept      = 0;
        std::size_t       refused   = 0;
        std::size_t       differing = 0;
        std::size_t       first     = n;
        for (std::size_t i = 0; i < n && i < want.count; ++i) {
            if (!s_pushed[i].kept) {
                first = first == n ? i : first;
                ++refused;
                continue;
            }
            if (kept >= logged || !same(log[kept].what, want.packets[i]) || log[kept].stamp != s_pushed[i].stamp) {
                ++differing;
            }
            ++kept;
        }
        std::printf("%s: %" PRIu32 " bytes, %u packets drained of %u, %" PRIu32
                    " dropped, the first of them packet %u of the stream, %u differing; %" PRIu32 " buffers; %" PRIu32
                    " interrupts, at most %" PRIu32 " bytes in one, at most %" PRIu32 " packets held of %u\n",
                    k_name, s_bytes, static_cast<unsigned>(logged), static_cast<unsigned>(want.count), dropped,
                    static_cast<unsigned>(first) + 1u, static_cast<unsigned>(differing), buffers, s_interrupts,
                    s_most_bytes, s_most_held, static_cast<unsigned>(k_capacity));
        EXPECT_EQ(s_bytes, midi_stream.size());
        EXPECT_EQ(n, want.count) << "the interrupt made the stream's packets";
        EXPECT_EQ(kept, logged) << "what was drained is what the pushes kept, and no more";
        EXPECT_EQ(differing, 0u) << "each in order, whole, with the stamp it was pushed with";
        EXPECT_EQ(refused, dropped) << "the pushes that kept none are the count of dropped";
        EXPECT_GT(dropped, 0u);
        EXPECT_EQ(first, k_capacity) << "the queue full of the stream's first packets, the next the first dropped";
        EXPECT_EQ(s_most_held, k_capacity);
        EXPECT_EQ(s_overruns, 0u) << "a board's: under QEMU the bit is never set";
    }

#else

    using voice_gain = catenae::gain<float, 2>;
    using voice_t    = decltype(voice_gain{catenae::gain_design<float>{0.0f, 32}} | example::lfo_filter);

    voice_t                     s_voice = voice_gain{catenae::gain_design<float>{0.0f, 32}} | example::lfo_filter;
    catenae::memory_of<voice_t> s_memory;

    /// A packet the handler was given, and the frame it was given at, counted from the first
    /// buffer's first frame.
    struct handed {
        catenae::packet what;
        std::uint32_t   frame;
    };

    /// What the handler keeps: each packet with its frame.
    struct voice_log {
        std::array<handed, k_most> log;
        std::size_t                logged;
        std::uint32_t              first; ///< the buffer's first frame: the buffers before it, times their frames
    };

    /// Whether a packet is a MIDI 2.0 Note On (opcode 9) or Note Off (opcode 8).
    bool is_note(const catenae::packet& p, std::uint32_t opcode) noexcept {
        return (p.words[0] >> 28u) == 4u && ((p.words[0] >> 20u) & 0xFu) == opcode;
    }

    /// A Note On opens the voice's gain and a Note Off closes it, from the packet's frame on;
    /// each packet is logged at its frame.
    void handle(voice_log& v, const catenae::packet& p, std::size_t frame) noexcept {
        if (v.logged < v.log.size()) {
            v.log[v.logged] = handed{p, v.first + static_cast<std::uint32_t>(frame)};
            ++v.logged;
        }
        if (is_note(p, 0x9u) || is_note(p, 0x8u)) {
            catenae::apply_design<voice_gain>(s_voice, catenae::gain_design<float>{is_note(p, 0x9u) ? 1.0f : 0.0f, 32});
        }
    }

    /// The frame the gain is first left open at: the first Note On that no Note Off follows at
    /// its own frame. The gain's ramp is 32 frames and its first frame is a 32nd of the way, so
    /// the voice's input, a constant, is not silent from that frame; before it the gain is 0.
    /// Returns false when no Note On is left open.
    bool first_open(const voice_log& v, std::uint32_t& frame) noexcept {
        for (std::size_t i = 0; i < v.logged; ++i) {
            if (!is_note(v.log[i].what, 0x9u)) {
                continue;
            }
            bool open = true; // until a note at the same frame says otherwise: the last of them stands
            for (std::size_t j = i + 1; j < v.logged && v.log[j].frame == v.log[i].frame; ++j) {
                if (is_note(v.log[j].what, 0x8u)) {
                    open = false;
                }
                else if (is_note(v.log[j].what, 0x9u)) {
                    open = true;
                }
            }
            if (open) {
                frame = v.log[i].frame;
                return true;
            }
        }
        return false;
    }

    /// Whether the chain stands at `frame` of the call: it has written the frame before and not
    /// this one. The second half rests on this chain writing a piece's frames alone into the
    /// caller's output, as the gain and the filter do; a chain that used the output's room past
    /// its piece would fail it with no defect of `play`.
    bool stands_at(const std::array<float, k_frames * 2u>& out, std::size_t frame) noexcept {
        if (frame >= k_frames) {
            return false; // no frame of the call
        }
        const float half   = 0.5f * k_unwritten;
        const bool  before = frame == 0u || (out[2u * frame - 2u] < half && out[2u * frame - 1u] < half);
        const bool  here   = out[2u * frame] > half && out[2u * frame + 1u] > half;
        return before && here;
    }

    /// The stamps, of the first `n`, that are not the frame of their reading, by two products in
    /// 64 bits and no call of the clock: counted from the first frame of the buffer it was
    /// reckoned from, a stamp is floor(6 since / 3125), `since` the reading's ticks after that
    /// buffer began, below zero for a reading behind it. Every buffer is `k_frames`.
    std::uint32_t misstamped(std::size_t n) noexcept {
        constexpr std::int64_t ticks  = k_numerator;
        constexpr std::int64_t frames = k_denominator;
        std::uint32_t          wrong  = 0;
        for (std::size_t i = 0; i < n; ++i) {
            const reckoned&    r      = s_reckoned[i];
            const auto         since  = static_cast<std::int32_t>(r.reading - r.began);
            const auto         stamp  = static_cast<std::int32_t>(s_pushed[i].stamp - r.buffer * k_frames);
            const std::int64_t scaled = static_cast<std::int64_t>(since) * frames;
            const std::int64_t whole  = static_cast<std::int64_t>(stamp) * ticks;
            wrong += whole <= scaled && scaled - whole < ticks ? 0u : 1u;
        }
        return wrong;
    }

    // A packet due in a call under a real interrupt: stamped with the frame of its reading, a
    // reading behind the latest buffer among them; handed over at its stamp plus the latency, the
    // chain cut there; one whose frame has passed handed over where the call stands and counted.
    // That an item is taken from its queue only after its handler is the host battery's
    // (tests/test_play.cpp): the handler here does not read the queue, and this image cannot
    // show it.
    // @relation(CAT-PLAY-003, CAT-PLAY-004, CAT-PLAY-006, CAT-FRAME-CLOCK-005, CAT-FRAME-CLOCK-006, scope=function)
    TEST(midi_uart, EachPacketIsHandedOverAtItsStampPlusTheLatencyOrCountedLate) {
        install();
        const expected_packets want    = expected();
        std::uint32_t          buffers = 0;
        const queue_t          q{};
        s_voice.reset(s_memory.state);
        catenae::sources<k_capacity>     src{&k_clock, &s_clock, {&s_queue}, 0u};
        std::array<float, k_frames * 2u> in{};
        std::array<float, k_frames * 2u> out{};
        std::array<float, k_frames>      cutoff{};
        in.fill(0.25f);
        cutoff.fill(0.1f);
        static voice_log voice{};
        std::uint32_t    uncut       = 0;     // packets handed over where the chain did not stand
        bool             sounded     = false; // a frame of the voice's output not 0
        std::uint32_t    first_sound = 0;     // the first such frame
        std::uint32_t    tail        = 0;     // whole buffers after every packet was handed over
        std::uint32_t    tail_sounds = 0;     // those of them with a frame not 0
        // Until every byte is read, every packet logged or dropped, and the tail's buffers run.
        while (buffers < 100000u && tail < k_tail) {
            const bool all = catenae::detail::atomic_load_relaxed(s_bytes) >= midi_stream.size()
                             && voice.logged + q.dropped(s_queue) >= want.count;
            const std::uint32_t now = counter();
            voice.first             = buffers * k_frames;
            catenae::detail::atomic_store_relaxed(s_began[buffers & 1u], now); // before the buffer is published
            out.fill(k_unwritten);
            catenae::play(
                s_voice, s_memory, in, out, src, now,
                [&](const catenae::packet& p, std::size_t frame) {
                    uncut += stands_at(out, frame) ? 0u : 1u;
                    handle(voice, p, frame);
                },
                catenae::control<example::lfo_filter_t, catenae::unit::frequency>(cutoff));
            bool sounds = false;
            for (std::size_t i = 0; i < k_frames; ++i) {
                if (out[2u * i] > 0.0f || out[2u * i] < 0.0f || out[2u * i + 1u] > 0.0f || out[2u * i + 1u] < 0.0f) {
                    if (!sounded) {
                        sounded     = true;
                        first_sound = voice.first + static_cast<std::uint32_t>(i);
                    }
                    sounds = true;
                }
            }
            if (all) { // every packet was handed over before this buffer began
                ++tail;
                tail_sounds += sounds ? 1u : 0u;
            }
            ++buffers;
            if (buffers == 1u) {
                // The producer starts once the clock has a buffer: before its first a stamp is 0
                // whatever the reading, and how many bytes came by then would be the host's pace.
                listen();
            }
            // The buffer's time: the next begins when the counter has moved its ticks.
            while (counter() - now < k_ticks) {
            }
        }
        const std::uint32_t dropped = q.dropped(s_queue);
        // The log against the stream: whole and in order.
        std::size_t differing = voice.logged == want.count ? 0u : 1u;
        for (std::size_t i = 0; i < voice.logged && i < want.count; ++i) {
            differing += same(voice.log[i].what, want.packets[i]) ? 0u : 1u;
        }
        // Each frame against the interrupt's record of the stamp. None dropped, the queue's order is
        // the pushes', so packet i's stamp is record i's.
        const std::size_t n          = made();
        std::uint32_t     on_frame   = 0; // handed over at the stamp plus the latency
        std::uint32_t     cut        = 0; // those of them not at a buffer's first frame
        std::uint32_t     later      = 0; // handed over after it
        std::uint32_t     early      = 0; // handed over before it
        std::uint32_t     adrift     = 0; // later, and not where the call stood
        std::uint32_t     unforced   = 0; // later, for no cause
        std::uint32_t     stale      = 0; // stamped with the old reading
        std::uint32_t     stale_late = 0; // those of them handed over after their frame
        for (std::size_t i = 0; i < voice.logged && i < n; ++i) {
            const std::uint32_t due   = s_pushed[i].stamp + k_clock.latency_frames();
            const auto          apart = static_cast<std::int32_t>(voice.log[i].frame - due);
            const bool          old   = i % 8u == 7u;
            stale += old ? 1u : 0u;
            stale_late += old && apart > 0 ? 1u : 0u;
            if (apart == 0) {
                ++on_frame;
                cut += voice.log[i].frame % k_frames != 0u ? 1u : 0u;
            }
            else if (apart < 0) {
                ++early;
            }
            else {
                ++later;
                // Where the call stood: a buffer's first frame, or the frame of the packet before.
                const bool stood =
                    voice.log[i].frame % k_frames == 0u || (i > 0u && voice.log[i].frame == voice.log[i - 1u].frame);
                adrift += stood ? 0u : 1u;
                // The cause. A reading that is not old is at or after the latest buffer's, or, where
                // the interrupt fell between the main loop's reading and the buffer's publishing, a
                // buffer's ticks or more after the buffer before's: its stamp is not before the first
                // frame of the buffer its push fell in, so its frame is in a call that begins after
                // the push, and that call hands it over on its frame unless the packet ahead of it
                // was handed over after that frame.
                const bool held = i > 0u && static_cast<std::int32_t>(voice.log[i - 1u].frame - due) > 0;
                unforced += old || held ? 0u : 1u;
            }
        }
        const std::uint32_t wrong_stamps = misstamped(n);
        std::uint32_t       open_frame   = 0;
        const bool          opened       = first_open(voice, open_frame);
        std::printf(
            "%s: %" PRIu32 " bytes, %u packets of %u, %" PRIu32 " dropped; %" PRIu32 " stamps not their reading's "
            "frame; %" PRIu32 " on their frame, %" PRIu32 " of them within a buffer, %" PRIu32 " later of %" PRIu32
            " counted late, %" PRIu32 " of them for no cause, %" PRIu32 " early, %" PRIu32 " of %" PRIu32
            " old readings late; %" PRIu32 " handed over where the chain did not stand; the voice from frame %" PRIu32
            ", opened at %" PRIu32 "; %" PRIu32 " buffers; %" PRIu32 " interrupts, at most %" PRIu32
            " bytes in one, at most %" PRIu32 " packets held of %u\n",
            k_name, s_bytes, static_cast<unsigned>(voice.logged), static_cast<unsigned>(want.count), dropped,
            wrong_stamps, on_frame, cut, later, src.late, unforced, early, stale_late, stale, uncut, first_sound,
            open_frame, buffers, s_interrupts, s_most_bytes, s_most_held, static_cast<unsigned>(k_capacity));
        EXPECT_EQ(s_bytes, midi_stream.size());
        EXPECT_EQ(differing, 0u) << "the log is the stream's packets, whole and in order";
        EXPECT_EQ(dropped, 0u);
        EXPECT_EQ(n, want.count) << "the interrupt made the stream's packets";
        EXPECT_EQ(wrong_stamps, 0u) << "a stamp that is not the frame of its reading";
        EXPECT_EQ(early, 0u) << "no packet before its stamp plus the latency";
        EXPECT_EQ(later, src.late) << "a packet handed over after its frame is counted late, and no other";
        EXPECT_EQ(adrift, 0u) << "a late packet is handed over where the call stands";
        EXPECT_EQ(unforced, 0u)
            << "a packet late though its reading was not old and nothing ahead of it was handed over after its frame";
        EXPECT_EQ(stale_late, stale)
            << "the test's own premise: a reading 2^30 ticks old is stamped behind any frame a call can hand it at";
        EXPECT_EQ(uncut, 0u)
            << "the chain had not run the call's frames before a packet's when it was handed over, or had run past it";
        EXPECT_GT(cut, 0u) << "no packet was on its frame within a buffer, though the first packet is stamped to be";
        EXPECT_TRUE(opened) << "the stream's last note is left open";
        EXPECT_TRUE(sounded);
        EXPECT_EQ(first_sound, open_frame)
            << "the voice is silent until the frame its first open note was handed at, which shows a cut only where "
               "that note opens within a buffer";
        EXPECT_EQ(tail, k_tail);
        EXPECT_EQ(tail_sounds, tail) << "each whole buffer after the last Note On sounds";
        EXPECT_EQ(s_overruns, 0u) << "a board's: under QEMU the bit is never set";
    }

#endif

} // namespace
