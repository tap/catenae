/// @file midi_sketch.h
/// Throwaway (docs/sketches/midi): the MIDI queue's pieces as docs/design/midi.md designs them,
/// over the library as it is on main. Nothing here is library code and nothing builds on it.
///
/// - `queue<T, Capacity>`: one producer, one consumer, every item kept in order until it is full,
///   the arriving item dropped and counted then (M10, M12, 8.2). Its state is plain words read and
///   written through the library's atomic operations, as `handoff`'s are, all zero at rest.
/// - `frame_clock`: the audio side publishes each buffer's first frame and the counter's reading
///   when it began; a producer turns its own reading into a frame by the ratio the design states
///   (M2, M13). Two slots and an index, so a producer that interrupts the audio side never waits.
/// - `packet` and `stamped`: a Universal MIDI Packet of up to four words, and a slot of the MIDI
///   queue, four words and a stamp (M11).
/// - `byte_parser`: MIDI 1.0's byte stream to packets of the MIDI 1.0 protocol (message types 1,
///   2 and 3), the group from its design (M14).
/// - `translator`: those packets into the MIDI 2.0 protocol (message type 4) by M2-104-UM's
///   Appendix D.3 (S23).
/// - `play`: a chain's call split at each packet due in it, the handler called between the pieces
///   (M1, M4, M8, M18).
//
// Copyright 2026 Timothy Place

#ifndef MIDI_SKETCH_H
#define MIDI_SKETCH_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <utility>

#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "catenae/span.h"

namespace sketch {

namespace cd = catenae::detail;


// ---------------------------------------------------------------------------------------------
// The queue (section 3)

/// One producer, one consumer, `Capacity` items, a power of two. The producer's push never
/// waits; when the queue is full it drops the arriving item and counts it.
template <typename T, std::size_t Capacity>
class queue {
    static_assert(std::is_trivially_copyable<T>::value, "sketch: a queue carries a trivially copyable item");
    static_assert(Capacity != 0 && (Capacity & (Capacity - 1)) == 0, "sketch: a queue's capacity is a power of two");
    static_assert(Capacity <= 0x80000000u, "sketch: a queue holds at most 2^31 items");

  public:
    static constexpr std::size_t capacity = Capacity;

    /// The ring and the words its two sides share: plain storage, at rest all zero.
    struct state {
        std::array<T, Capacity> ring;    ///< item i at i % Capacity
        std::uint32_t           head;    ///< items pushed, wrapping; the producer's
        std::uint32_t           tail;    ///< items taken, wrapping; the consumer's
        std::uint32_t           dropped; ///< the producer's count of items it dropped, full
    };

    /// The producer, and only it. Returns false, and counts, when the queue was full.
    bool push(state& st, const T& item) const noexcept {
        const std::uint32_t head = cd::atomic_load_relaxed(st.head);
        const std::uint32_t tail = cd::atomic_load_acquire(st.tail);
        if (head - tail == static_cast<std::uint32_t>(Capacity)) {
            cd::atomic_store_relaxed(st.dropped, cd::atomic_load_relaxed(st.dropped) + 1u);
            return false;
        }
        st.ring[head & (Capacity - 1)] = item;
        cd::atomic_store_release(st.head, head + 1u);
        return true;
    }

    /// The consumer, and only it: the oldest item, or null when it is empty. It stays until `pop`.
    const T* front(state& st) const noexcept {
        const std::uint32_t tail = cd::atomic_load_relaxed(st.tail);
        const std::uint32_t head = cd::atomic_load_acquire(st.head);
        return head == tail ? nullptr : &st.ring[tail & (Capacity - 1)];
    }

    /// The consumer, and only it: the oldest item gone. Only after `front` gave one.
    void pop(state& st) const noexcept {
        cd::atomic_store_release(st.tail, cd::atomic_load_relaxed(st.tail) + 1u);
    }

    /// Either side: the items dropped so far.
    std::uint32_t dropped(state& st) const noexcept {
        return cd::atomic_load_relaxed(st.dropped);
    }
};


// ---------------------------------------------------------------------------------------------
// The frame clock (section 4)

/// What the clock is told: the counter's ticks in a frame as a ratio of integers, numerator over
/// denominator (25 MHz at 48 kHz is 3125 / 6), and the latency a packet is applied after its stamp,
/// one buffer (S22). `from_spec` makes the multiplier a producer converts by.
struct frame_clock_design {
    std::uint32_t ticks_numerator;   ///< ticks in `ticks_denominator` frames
    std::uint32_t ticks_denominator;
    std::uint32_t latency_frames;    ///< a buffer
    std::uint32_t frames_per_tick_q32; ///< ceil(2^32 denominator / numerator), the producer's multiplier
};

/// A tick is shorter than a frame: `numerator` is above `denominator`, and so the multiplier fits.
constexpr frame_clock_design make_frame_clock(std::uint32_t numerator, std::uint32_t denominator,
                                              std::uint32_t latency_frames) noexcept {
    return numerator <= denominator
               ? frame_clock_design{0u, 0u, 0u, 0u}
               : frame_clock_design{numerator, denominator, latency_frames,
                                    static_cast<std::uint32_t>(((static_cast<std::uint64_t>(denominator) << 32) +
                                                                numerator - 1u) /
                                                               numerator)};
}

/// The clock's shared words. The audio side writes the slot the latest buffer does not name, then
/// publishes its index; the producer reads the index, then the slot it names. On one core, where
/// the producer is an interrupt, the audio side cannot run while it reads, and the slot is whole;
/// on two, the audio side may begin to rewrite that slot once it has published the next index, so
/// a producer reads the index again and reads again if it moved at all, a seqlock of two slots.
/// The slot's words are written with release and read with acquire, so a producer that reads a
/// word of a rewrite has seen the index that came before it: no fence, which the thread sanitizer
/// does not model.
struct frame_clock_state {
    std::uint32_t frame[2];  ///< a buffer's first frame, wrapping
    std::uint32_t ticks[2];  ///< the counter when it began
    std::uint32_t published; ///< buffers published; its low bit names the slot; 0 is none yet
    std::uint32_t next_frame; ///< the audio side's own: the next buffer's first frame
};

class frame_clock {
  public:
    explicit constexpr frame_clock(const frame_clock_design& d) noexcept
    : m_design(d) {}

    const frame_clock_design& design() const noexcept {
        return m_design;
    }

    /// The audio side, at a buffer's start: `ticks` is the counter when the buffer began. Returns
    /// the buffer's first frame.
    std::uint32_t begin(frame_clock_state& st, std::uint32_t ticks) const noexcept {
        const std::uint32_t n    = cd::atomic_load_relaxed(st.published) + 1u;
        const std::uint32_t slot = n & 1u;
        // Released, so a producer that acquires either word has seen the index published last
        // time, and sees that it moved when it reads it again.
        cd::atomic_store_release(st.frame[slot], st.next_frame);
        cd::atomic_store_release(st.ticks[slot], ticks);
        cd::atomic_store_release(st.published, n);
        return st.next_frame;
    }

    /// The audio side, after the buffer: its frames counted.
    void end(frame_clock_state& st, std::uint32_t frames) const noexcept {
        st.next_frame += frames;
    }

    /// The frames in `since` ticks, floor(since denominator / numerator) exactly: the multiply by the
    /// ceiling's multiplier is that or one more (its error is below 2^-32 a tick, so below a frame
    /// over 2^32 ticks), and one more is told by a product of the integers and taken back.
    std::uint32_t frames_since(std::uint32_t since) const noexcept {
        std::uint32_t frames = static_cast<std::uint32_t>(
            (static_cast<std::uint64_t>(since) * m_design.frames_per_tick_q32) >> 32);
        if (static_cast<std::uint64_t>(frames) * m_design.ticks_numerator >
            static_cast<std::uint64_t>(since) * m_design.ticks_denominator) {
            frames -= 1u;
        }
        return frames;
    }

    /// ceil(ticks denominator / numerator): the frames a reading `ticks` before a buffer's start
    /// lies behind it.
    std::uint32_t frames_until(std::uint32_t ticks) const noexcept {
        const std::uint32_t frames = frames_since(ticks);
        return static_cast<std::uint64_t>(frames) * m_design.ticks_numerator <
                       static_cast<std::uint64_t>(ticks) * m_design.ticks_denominator
                   ? frames + 1u
                   : frames;
    }

    /// A producer: the frame the counter's reading `ticks` falls in, a reading within 2^31 ticks
    /// of the latest buffer's start either side. Before any buffer, 0.
    std::uint32_t stamp(frame_clock_state& st, std::uint32_t ticks) const noexcept {
        for (;;) {
            const std::uint32_t n = cd::atomic_load_acquire(st.published);
            if (n == 0u) {
                return 0u;
            }
            const std::uint32_t slot  = n & 1u;
            const std::uint32_t frame = cd::atomic_load_acquire(st.frame[slot]);
            const std::uint32_t began = cd::atomic_load_acquire(st.ticks[slot]);
            // The slot is whole if no later index was published: the next would rewrite the other
            // slot, but the one after may already be rewriting this one.
            if (cd::atomic_load_relaxed(st.published) == n) {
                // A reading taken before the buffer began, the audio side having published it
                // between the reading and the stamp, is behind it: a frame of the buffer before.
                const std::uint32_t since = ticks - began;
                if (since < 0x80000000u) {
                    return frame + frames_since(since);
                }
                return frame - frames_until(0u - since);
            }
        }
    }

  private:
    frame_clock_design m_design;
};


// ---------------------------------------------------------------------------------------------
// Packets (M11)

/// A Universal MIDI Packet: its message type in the top four bits of its first word, which fixes
/// its size (M2-104-UM 2.1.4); the words it does not use are zero.
struct packet {
    std::array<std::uint32_t, 4> words;

    constexpr std::uint32_t message_type() const noexcept {
        return words[0] >> 28;
    }

    constexpr std::uint32_t group() const noexcept {
        return (words[0] >> 24) & 0xFu;
    }
};

/// Words in a packet of each message type, M2-104-UM's Table 4.
constexpr std::uint32_t packet_words(std::uint32_t message_type) noexcept {
    constexpr std::uint8_t table[16] = {1, 1, 1, 2, 2, 4, 1, 1, 2, 2, 2, 3, 3, 4, 4, 4};
    return table[message_type & 0xFu];
}

/// A slot of the MIDI queue: a packet and its stamp, 20 bytes whatever its size (M11).
struct stamped {
    packet        what;
    std::uint32_t stamp; ///< the frame it arrived in, by the frame clock
};

template <std::size_t Capacity>
using midi_queue = queue<stamped, Capacity>;


// ---------------------------------------------------------------------------------------------
// The byte parser (section 5)

/// MIDI 1.0's bytes to packets of the MIDI 1.0 protocol: system messages as type 1, channel voice
/// as type 2, SysEx as type 3 in pieces of up to six bytes. `Emit` is called with each packet.
struct byte_parser_design {
    std::uint32_t group; ///< 0 to 15, the first by default (M14)
};

struct byte_parser_state {
    std::uint8_t status;        ///< running status, or the system common being gathered; 0 is none
    std::uint8_t needed;        ///< data bytes the message being gathered still needs
    std::uint8_t data[2];       ///< those gathered
    std::uint8_t in_sysex;      ///< 1 inside SysEx
    std::uint8_t sysex_started; ///< 1 once its first piece is sent
    std::uint8_t sysex_count;   ///< bytes held for the next piece
    std::uint8_t sysex[6];
    std::uint8_t gathered;      ///< data bytes gathered of the message
};

class byte_parser {
  public:
    explicit constexpr byte_parser(byte_parser_design d = {0u}) noexcept
    : m_group(d.group << 24) {}

    template <typename Emit>
    void feed(byte_parser_state& st, std::uint8_t b, Emit&& emit) const noexcept {
        if (b >= 0xF8u) {
            // Real-time: anywhere, even inside another message or SysEx, which it leaves as it was.
            if (b != 0xF9u && b != 0xFDu) {
                emit(packet{{0x10000000u | m_group | (static_cast<std::uint32_t>(b) << 16), 0u, 0u, 0u}});
            }
            return;
        }
        if (b >= 0x80u) {
            if (st.in_sysex != 0u) {
                // Any status byte but real-time ends SysEx; F7 is its own end.
                end_sysex(st, emit);
                if (b == 0xF7u) {
                    return;
                }
            }
            if (b == 0xF0u) {
                st.in_sysex      = 1u;
                st.sysex_started = 0u;
                st.sysex_count   = 0u;
                st.status        = 0u;
                st.needed        = 0u;
                return;
            }
            if (b >= 0xF0u) {
                // System common clears running status.
                st.status   = 0u;
                st.needed   = 0u;
                st.gathered = 0u;
                switch (b) {
                    case 0xF1u: // MIDI time code quarter frame
                    case 0xF3u: // song select
                        st.status = b;
                        st.needed = 1u;
                        break;
                    case 0xF2u: // song position
                        st.status = b;
                        st.needed = 2u;
                        break;
                    case 0xF6u: // tune request
                        emit(packet{{0x10000000u | m_group | (0xF6u << 16), 0u, 0u, 0u}});
                        break;
                    default: // F4, F5 undefined, F7 alone: ignored
                        break;
                }
                return;
            }
            st.status   = b;
            st.needed   = data_bytes(b);
            st.gathered = 0u;
            return;
        }
        // A data byte.
        if (st.in_sysex != 0u) {
            if (st.sysex_count == 6u) {
                send_sysex(st, st.sysex_started != 0u ? 2u : 1u, emit); // continue, or start
            }
            st.sysex[st.sysex_count++] = b;
            return;
        }
        if (st.status == 0u) {
            return; // no running status: dropped
        }
        st.data[st.gathered++] = b;
        if (st.gathered < st.needed) {
            return;
        }
        const std::uint32_t d0 = st.data[0];
        const std::uint32_t d1 = st.needed == 2u ? st.data[1] : 0u;
        const std::uint32_t mt = st.status >= 0xF0u ? 0x10000000u : 0x20000000u;
        emit(packet{{mt | m_group | (static_cast<std::uint32_t>(st.status) << 16) | (d0 << 8) | d1, 0u, 0u, 0u}});
        st.gathered = 0u;
        if (st.status >= 0xF0u) {
            st.status = 0u; // a system common message is not running status
        }
    }

  private:
    static constexpr std::uint8_t data_bytes(std::uint8_t status) noexcept {
        const std::uint8_t kind = status & 0xF0u;
        return (kind == 0xC0u || kind == 0xD0u) ? 1u : 2u;
    }

    template <typename Emit>
    void send_sysex(byte_parser_state& st, std::uint32_t kind, Emit& emit) const noexcept {
        std::uint32_t w0 = 0x30000000u | m_group | (kind << 20) | (static_cast<std::uint32_t>(st.sysex_count) << 16);
        std::uint32_t w1 = 0u;
        const std::uint8_t* s = st.sysex;
        const std::uint32_t c = st.sysex_count;
        if (c > 0u) w0 |= static_cast<std::uint32_t>(s[0]) << 8;
        if (c > 1u) w0 |= s[1];
        if (c > 2u) w1 |= static_cast<std::uint32_t>(s[2]) << 24;
        if (c > 3u) w1 |= static_cast<std::uint32_t>(s[3]) << 16;
        if (c > 4u) w1 |= static_cast<std::uint32_t>(s[4]) << 8;
        if (c > 5u) w1 |= s[5];
        emit(packet{{w0, w1, 0u, 0u}});
        st.sysex_started = 1u;
        st.sysex_count   = 0u;
    }

    template <typename Emit>
    void end_sysex(byte_parser_state& st, Emit& emit) const noexcept {
        send_sysex(st, st.sysex_started != 0u ? 3u : 0u, emit); // end, or complete
        st.in_sysex = 0u;
    }

    std::uint32_t m_group;
};


// ---------------------------------------------------------------------------------------------
// The translation (section 5.2)

/// M2-104-UM's Min-Center-Max scaling, from `src` bits to `dst`: a shift at and below the centre,
/// the bits below the top one repeated above it, so the largest value is the largest.
constexpr std::uint32_t scale_up(std::uint32_t value, std::uint32_t src_bits, std::uint32_t dst_bits) noexcept {
    const std::uint32_t scale_bits = dst_bits - src_bits;
    std::uint32_t       shifted    = value << scale_bits;
    const std::uint32_t center     = 1u << (src_bits - 1u);
    if (value <= center) {
        return shifted;
    }
    const std::uint32_t repeat_bits = src_bits - 1u;
    const std::uint32_t repeat_mask = (1u << repeat_bits) - 1u;
    std::uint32_t       repeat      = value & repeat_mask;
    if (scale_bits > repeat_bits) {
        repeat <<= scale_bits - repeat_bits;
    }
    else {
        repeat >>= repeat_bits - scale_bits;
    }
    while (repeat != 0u) {
        shifted |= repeat;
        repeat >>= repeat_bits;
    }
    return shifted;
}

/// What the translation remembers of each channel of one group: the parameter number a data entry
/// goes to, and the bank a program change carries.
struct translator_state {
    struct channel {
        std::uint8_t param_msb;
        std::uint8_t param_lsb;
        std::uint8_t param_kind; ///< 0 none, 1 registered (101, 100), 2 assignable (99, 98)
        std::uint8_t param_have; ///< bit 0 the number's MSB has come, bit 1 its LSB
        std::uint8_t data_msb;   ///< the latest CC 6
        std::uint8_t data_held;  ///< 1 while a CC 6 has come that no message has carried yet
        std::uint8_t bank_msb;
        std::uint8_t bank_lsb;
        std::uint8_t bank_valid; ///< 1 once CC 0 or 32 has come; kept for later program changes
    };
    std::array<channel, 16> channels;
};

class translator {
  public:
    /// A MIDI 1.0 protocol packet in; a MIDI 2.0 protocol packet out through `emit`, or none (a
    /// parameter number or a bank held), or the packet itself where it is not type 2.
    template <typename Emit>
    void feed(translator_state& st, const packet& p, Emit&& emit) const noexcept {
        if (p.message_type() != 2u) {
            emit(p);
            return;
        }
        const std::uint32_t w      = p.words[0];
        const std::uint32_t head   = w & 0xFF000000u;            // type and group
        const std::uint32_t op     = (w >> 20) & 0xFu;
        const std::uint32_t chan   = (w >> 16) & 0xFu;
        const std::uint32_t d0     = (w >> 8) & 0x7Fu;
        const std::uint32_t d1     = w & 0x7Fu;
        const std::uint32_t out0   = (head & 0x0F000000u) | 0x40000000u | (op << 20) | (chan << 16);
        auto&               ch     = st.channels[chan];
        switch (op) {
            case 0x8u: // note off
                emit(packet{{out0 | (d0 << 8), scale_up(d1, 7, 16) << 16, 0u, 0u}});
                return;
            case 0x9u: // note on; velocity 0 is a note off
                if (d1 == 0u) {
                    emit(packet{{(out0 & ~0x00F00000u) | (0x8u << 20) | (d0 << 8), 0x8000u << 16, 0u, 0u}});
                }
                else {
                    emit(packet{{out0 | (d0 << 8), scale_up(d1, 7, 16) << 16, 0u, 0u}});
                }
                return;
            case 0xAu: // poly pressure
                emit(packet{{out0 | (d0 << 8), scale_up(d1, 7, 32), 0u, 0u}});
                return;
            case 0xBu:
                control_change(ch, out0, d0, d1, emit);
                return;
            case 0xCu: { // program change, with the bank held
                const std::uint32_t valid = ch.bank_valid;
                emit(packet{{out0 | valid, (d0 << 24) | (valid != 0u ? (static_cast<std::uint32_t>(ch.bank_msb) << 8) | ch.bank_lsb : 0u),
                             0u, 0u}});
                return;
            }
            case 0xDu: // channel pressure
                emit(packet{{out0, scale_up(d0, 7, 32), 0u, 0u}});
                return;
            case 0xEu: // pitch bend, 14 bits
                emit(packet{{out0, scale_up(d0 | (d1 << 7), 14, 32), 0u, 0u}});
                return;
            default:
                return;
        }
    }

  private:
    /// The gathered RPN or NRPN, if the number is whole and not the null function (7F 7F).
    template <typename Emit>
    static void send_parameter(const translator_state::channel& ch, std::uint32_t out0, std::uint32_t lsb,
                               Emit& emit) noexcept {
        if (ch.param_kind == 0u || ch.param_have != 3u || (ch.param_msb == 0x7Fu && ch.param_lsb == 0x7Fu)) {
            return;
        }
        const std::uint32_t op  = ch.param_kind == 1u ? 0x2u : 0x3u;
        const std::uint32_t v14 = (static_cast<std::uint32_t>(ch.data_msb) << 7) | lsb;
        // M19: an RPN whose index (its LSB) is 0 to 31 by zero extension, M2-115-U's 4.1; every
        // other value by Min-Center-Max.
        const std::uint32_t v32 = (ch.param_kind == 1u && ch.param_lsb < 32u) ? v14 << 18 : scale_up(v14, 14, 32);
        emit(packet{{(out0 & ~0x00F00000u) | (op << 20) | (static_cast<std::uint32_t>(ch.param_msb) << 8) | ch.param_lsb,
                     v32, 0u, 0u}});
    }

    /// D.3.3: CC 6, 98, 99, 100 and 101 are held; an RPN or NRPN is sent on a CC 38, on a later
    /// CC 6, or on a new CC 98 to 101 that ends the last; none of the six is sent alone. CC 0 and
    /// 32 are held for a program change (D.3.4). Every other controller is sent as itself, a
    /// 14-bit pair as two (D.3.3).
    template <typename Emit>
    static void control_change(translator_state::channel& ch, std::uint32_t out0, std::uint32_t index,
                               std::uint32_t value, Emit& emit) noexcept {
        const auto v = static_cast<std::uint8_t>(value);
        switch (index) {
            case 0u:
                ch.bank_msb   = v;
                ch.bank_valid = 1u;
                return;
            case 32u:
                ch.bank_lsb   = v;
                ch.bank_valid = 1u;
                return;
            case 98u:
            case 99u:
            case 100u:
            case 101u: {
                if (ch.data_held != 0u) {
                    send_parameter(ch, out0, 0u, emit); // the last one has ended, its LSB 0
                    ch.data_held = 0u;
                }
                const std::uint8_t kind = index >= 100u ? 1u : 2u;
                if (kind != ch.param_kind) {
                    ch.param_have = 0u;
                    ch.param_kind = kind;
                }
                if (index == 101u || index == 99u) {
                    ch.param_msb = v;
                    ch.param_have |= 1u;
                }
                else {
                    ch.param_lsb = v;
                    ch.param_have |= 2u;
                }
                return;
            }
            case 6u:
                if (ch.data_held != 0u) {
                    send_parameter(ch, out0, 0u, emit); // a subsequent CC 6
                }
                ch.data_msb  = v;
                ch.data_held = 1u;
                return;
            case 38u:
                if (ch.data_held != 0u) {
                    send_parameter(ch, out0, value, emit);
                    ch.data_held = 0u;
                }
                return;
            default:
                emit(packet{{out0 | (index << 8), scale_up(value, 7, 32), 0u, 0u}});
                return;
        }
    }
};


// ---------------------------------------------------------------------------------------------
// The helper (section 6)

/// The consumer's side of the sources a call drains: the frame clock and up to `N` queues.
template <std::size_t Capacity, std::size_t N>
struct sources {
    const frame_clock*                                    clock;
    frame_clock_state*                                    clock_state;
    std::array<typename midi_queue<Capacity>::state*, N> queues;
    std::uint32_t                                         late; ///< packets applied after their frame
};

namespace detail {

    /// A buffer of any extent as one of dynamic extent, so a call of a fixed extent is split as
    /// any other (M18).
    template <typename V, std::size_t E>
    catenae::span<V> as_dynamic(catenae::span<V, E> s) noexcept {
        return catenae::span<V>(s.data(), s.size());
    }

    /// A piece of a control: the same stage and unit, a dynamic extent.
    template <typename Stage, typename Unit, typename V, std::size_t E>
    auto piece(const catenae::control_view<Stage, Unit, V, E>& c, std::size_t at, std::size_t n) noexcept {
        return catenae::control_view<Stage, Unit, V, catenae::dynamic_extent>(c.values().subspan(at, n));
    }

} // namespace detail

/// A chain's call over `in`'s frames, split at each packet due in it; `handle(packet, frame)` is
/// called between the pieces, `frame` the packet's within the call. `ticks` is the counter when
/// the buffer began; `in` and `out` are spans of any extent. Due: a packet whose stamp and latency
/// fall before the call's last frame; one
/// already past is applied at frame 0 and counted late. Two queues are merged by stamp, the lower
/// index first at one frame. Returns the frames written.
template <typename Chain, typename State, typename Workspace, typename In, typename Out, std::size_t Capacity,
          std::size_t N, typename Handle, typename... Cs>
std::size_t play(const Chain& chain, State& st, Workspace& ws, In in_buffer, Out out_buffer, sources<Capacity, N>& src,
                 std::uint32_t ticks, Handle&& handle, const Cs&... cs) noexcept {
    static_assert(Chain::input_group == 1,
                  "sketch: play splits a call at a packet's frame, so its chain must take any count of frames: a "
                  "chain whose input_group is above 1 cannot be played (M18)");
    const auto in  = detail::as_dynamic(in_buffer);
    const auto out = detail::as_dynamic(out_buffer);
    using in_port               = typename Chain::input_port;
    using out_port              = typename Chain::output_port;
    constexpr std::size_t in_ch  = in_port::channels;
    constexpr std::size_t out_ch = out_port::channels;
    const std::size_t   frames  = in.size() / in_ch;
    const frame_clock&  clock   = *src.clock;
    const std::uint32_t first   = clock.begin(*src.clock_state, ticks);
    const std::uint32_t latency = clock.design().latency_frames;
    const midi_queue<Capacity> q{};
    std::size_t done    = 0;
    std::size_t written = 0;
    for (;;) {
        // The earliest due packet across the queues, the lower index first at one frame; with
        // none, the call's end.
        std::size_t   which = N;
        std::uint32_t at    = static_cast<std::uint32_t>(frames);
        bool          late  = false;
        for (std::size_t i = 0; i < N; ++i) {
            const stamped* s = q.front(*src.queues[i]);
            if (s == nullptr) {
                continue;
            }
            const auto d = static_cast<std::int32_t>(s->stamp + latency - first);
            if (d >= static_cast<std::int32_t>(frames)) {
                continue;
            }
            const std::uint32_t f = d < 0 ? 0u : static_cast<std::uint32_t>(d);
            if (which == N || f < at) {
                which = i;
                at    = f;
                late  = d < 0;
            }
        }
        if (at > done) {
            const std::size_t n = at - done;
            written += chain.process(st, ws, in.subspan(done * in_ch, n * in_ch), out.subspan(written * out_ch),
                                     detail::piece(cs, done, n)...);
            done = at;
        }
        if (which == N) {
            break;
        }
        const stamped* s = q.front(*src.queues[which]);
        src.late += late ? 1u : 0u;
        handle(s->what, static_cast<std::size_t>(at));
        q.pop(*src.queues[which]);
    }
    clock.end(*src.clock_state, static_cast<std::uint32_t>(frames));
    return written;
}

} // namespace sketch

#endif // MIDI_SKETCH_H
