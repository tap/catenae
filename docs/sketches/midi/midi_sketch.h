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
#include <tuple>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <utility>

#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "catenae/expected.h"
#include "catenae/span.h"
#include "catenae/with.h"
#include "catenae/detail/views.h"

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

/// What the clock is asked for: the counter's ticks in a frame as a ratio of integers, numerator
/// over denominator (25 MHz at 48 kHz is 3125 / 6), and the latency a packet is applied after its
/// stamp, the largest call's frames (S22, M24). A spec, with a setter for each member (CAT-STAGE-015).
struct frame_clock_spec {
    std::uint32_t ticks_numerator;   ///< ticks in `ticks_denominator` frames
    std::uint32_t ticks_denominator;
    std::uint32_t latency_frames;    ///< the largest call's frames

    constexpr frame_clock_spec with_ticks_numerator(std::uint32_t value) const noexcept {
        return catenae::with(*this, &frame_clock_spec::ticks_numerator, value);
    }

    constexpr frame_clock_spec with_ticks_denominator(std::uint32_t value) const noexcept {
        return catenae::with(*this, &frame_clock_spec::ticks_denominator, value);
    }

    constexpr frame_clock_spec with_latency_frames(std::uint32_t value) const noexcept {
        return catenae::with(*this, &frame_clock_spec::latency_frames, value);
    }
};

/// The spec and what a producer converts by, made by `from_spec`. With the denominator d = q n + r
/// (n the numerator), a tick is q whole frames and r / n of one: 0 and r = d for a counter faster
/// than the frames (25 MHz at 48 kHz), 48 and 0 for a millisecond's counter at 48 kHz.
struct frame_clock_design {
    std::uint32_t ticks_numerator;
    std::uint32_t ticks_denominator;
    std::uint32_t latency_frames;
    std::uint32_t whole_frames_per_tick; ///< q = floor(denominator / numerator)
    std::uint32_t fraction_numerator;    ///< r = denominator mod numerator
    std::uint32_t frames_per_tick_q32;   ///< ceil(2^32 r / numerator), the fraction's multiplier

    /// Refuses a ratio or a latency of 0 (`invalid_argument`). Any other ratio of 32-bit integers
    /// is taken, a counter slower than the frames among them (a 32.768 kHz RTC, a millisecond).
    static constexpr catenae::expected<frame_clock_design, catenae::status> from_spec(
        const frame_clock_spec& spec) noexcept {
        if (spec.ticks_numerator == 0u || spec.ticks_denominator == 0u || spec.latency_frames == 0u) {
            return catenae::unexpected<catenae::status>(catenae::status::invalid_argument);
        }
        const std::uint32_t r = spec.ticks_denominator % spec.ticks_numerator;
        return frame_clock_design{
            spec.ticks_numerator, spec.ticks_denominator, spec.latency_frames,
            spec.ticks_denominator / spec.ticks_numerator, r,
            static_cast<std::uint32_t>(((static_cast<std::uint64_t>(r) << 32) + spec.ticks_numerator - 1u) /
                                       spec.ticks_numerator)};
    }
};

/// The clock's shared words, the audio side's alone to write; any number of producers read them
/// (M22). The audio side writes the slot the latest buffer does not name, then publishes its index;
/// a producer reads the index, then the slot it names, then the index again, and reads again if it
/// moved at all: a seqlock of two slots, lock-free and not wait-free. Wherever the audio side can
/// run while a producer reads (another core, or an interrupt of higher priority than the
/// producer's), it may begin to rewrite that slot once it has published the next index, which the
/// second read sees.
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
    using design_type = frame_clock_design;

    explicit constexpr frame_clock(const frame_clock_design& d) noexcept
    : m_design(d) {}

    /// The clock of a spec, or the designer's status.
    static constexpr catenae::expected<frame_clock, catenae::status> from_spec(const frame_clock_spec& spec) noexcept {
        const auto d = frame_clock_design::from_spec(spec);
        if (!d.has_value()) {
            return catenae::unexpected<catenae::status>(d.error());
        }
        return frame_clock(d.value());
    }

    const frame_clock_design& design() const noexcept {
        return m_design;
    }

    /// The audio side, at a buffer's start: `ticks` is the counter when the buffer began. Returns
    /// the buffer's first frame.
    std::uint32_t begin(frame_clock_state& st, std::uint32_t ticks) const noexcept {
        // The count skips 0, which is no buffer yet: from 2^32 - 1 it goes to 2, so its low bit
        // still alternates and names the slot the latest does not.
        const std::uint32_t next = cd::atomic_load_relaxed(st.published) + 1u;
        const std::uint32_t n    = next == 0u ? 2u : next;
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

    /// floor(since r / numerator) exactly: the multiply by the ceiling's multiplier is that or one
    /// more (its error is below 2^-32 a tick, so below a frame over 2^32 ticks), and one more is
    /// told by a product of the integers and taken back.
    std::uint32_t fraction_since(std::uint32_t since) const noexcept {
        const std::uint32_t r      = m_design.fraction_numerator;
        std::uint32_t       frames = static_cast<std::uint32_t>(
            (static_cast<std::uint64_t>(since) * m_design.frames_per_tick_q32) >> 32);
        if (static_cast<std::uint64_t>(frames) * m_design.ticks_numerator > static_cast<std::uint64_t>(since) * r) {
            frames -= 1u;
        }
        return frames;
    }

    /// The frames in `since` ticks, floor(since denominator / numerator) modulo 2^32: since q whole
    /// frames, and the fraction's.
    std::uint32_t frames_since(std::uint32_t since) const noexcept {
        return since * m_design.whole_frames_per_tick + fraction_since(since);
    }

    /// ceil(ticks denominator / numerator) modulo 2^32: the frames a reading `ticks` before a
    /// buffer's start lies behind it.
    std::uint32_t frames_until(std::uint32_t ticks) const noexcept {
        const std::uint32_t r     = m_design.fraction_numerator;
        const std::uint32_t frac  = fraction_since(ticks);
        const std::uint32_t whole = ticks * m_design.whole_frames_per_tick;
        return static_cast<std::uint64_t>(frac) * m_design.ticks_numerator < static_cast<std::uint64_t>(ticks) * r
                   ? whole + frac + 1u
                   : whole + frac;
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

    constexpr byte_parser_design with_group(std::uint32_t value) const noexcept {
        return catenae::with(*this, &byte_parser_design::group, value);
    }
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
    using design_type = byte_parser_design;

    explicit constexpr byte_parser(byte_parser_design d = {0u}) noexcept
    : m_group((d.group & 0xFu) << 24) {}

    /// The parser of a group, or `out_of_range` above 15: a packet's group is four bits, and a
    /// larger one would reach its message type.
    static constexpr catenae::expected<byte_parser, catenae::status> from_spec(const byte_parser_design& d) noexcept {
        if (d.group > 15u) {
            return catenae::unexpected<catenae::status>(catenae::status::out_of_range);
        }
        return byte_parser(d);
    }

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
        std::uint8_t data_valid; ///< 1 once a CC 6 has come for this number, until the number changes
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
    /// CC 6, or on a new CC 98 to 101 that ends the last. A CC 6 stays valid until the number
    /// changes, so a CC 38 alone is a fine adjustment of it and is sent (MIDI 1.0 p. 12, its rule 6
    /// on p. 17). A CC 6 that no CC 38 follows is held until the next of those, without bound, a
    /// Limit (M25). CC 0 and 32 are held for a program change (D.3.4), a new CC 0 setting the LSB to
    /// 0 (p. 12). Every other controller is sent as itself, a 14-bit pair as two (D.3.3).
    template <typename Emit>
    static void control_change(translator_state::channel& ch, std::uint32_t out0, std::uint32_t index,
                               std::uint32_t value, Emit& emit) noexcept {
        const auto v = static_cast<std::uint8_t>(value);
        switch (index) {
            case 0u:
                ch.bank_msb   = v;
                ch.bank_lsb   = 0u; // an MSB sets the LSB to zero (MIDI 1.0 p. 12)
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
                ch.data_valid = 0u; // a new number: its CC 6 is to come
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
                ch.data_msb   = v;
                ch.data_valid = 1u;
                ch.data_held  = 1u;
                return;
            case 38u:
                if (ch.data_valid != 0u) {
                    send_parameter(ch, out0, value, emit); // with the CC 6 held, or alone: a fine adjustment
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

/// The consumer's side of the sources a call drains: the frame clock and one queue of each
/// capacity named, each of its own (M29).
template <std::size_t... Capacities>
struct sources {
    const frame_clock*                                        clock;
    frame_clock_state*                                        clock_state;
    std::tuple<typename midi_queue<Capacities>::state*...> queues;
    std::uint32_t                                             late; ///< packets applied after their frame
};

/// The draft's code for a call longer than the clock's latency (M24): a boundary code the library's
/// `check` does not have yet, beside `key_length`.
inline constexpr catenae::check call_above_latency = static_cast<catenae::check>(12);

namespace detail {

    /// Whether a caller's buffer is of a fixed extent: a `std::array` of values or a span of one.
    template <typename T>
    struct fixed_extent : std::false_type {};

    template <typename V, std::size_t N>
    struct fixed_extent<std::array<V, N>> : std::bool_constant<std::is_arithmetic<V>::value> {
        static constexpr std::size_t values = N;
    };

    template <typename V, std::size_t E>
    struct fixed_extent<catenae::span<V, E>> : std::bool_constant<E != catenae::dynamic_extent> {
        static constexpr std::size_t values = E;
    };

    /// The caller's input as the chain's input view, of dynamic extent (M18, M23): what converts
    /// to it, or a planar chain's channels in the caller's own containers (CAT-CHAIN-019).
    template <typename Chain, typename In>
    typename Chain::input_port::input_view in_view_of(const In& in) noexcept {
        using views = cd::views<typename Chain::input_port>;
        if constexpr (std::is_convertible<const In&, typename Chain::input_port::input_view>::value) {
            return typename Chain::input_port::input_view(in);
        }
        else {
            return views::in_of_channels(in);
        }
    }

    /// The caller's output the same way; an lvalue is written in place, never copied.
    template <typename Chain, typename Out>
    typename Chain::output_port::output_view out_view_of(Out& out) noexcept {
        using views = cd::views<typename Chain::output_port>;
        if constexpr (std::is_convertible<Out&, typename Chain::output_port::output_view>::value) {
            return typename Chain::output_port::output_view(out);
        }
        else {
            return views::out_of_channels(out);
        }
    }

    /// The values a frame of a control (1) or a key (its channels), as the chain counts them.
    template <typename Chain, typename C>
    constexpr std::size_t width() noexcept {
        return cd::is_key_view<C>::value
                   ? cd::call_facts<catenae::dynamic_extent, typename Chain::controls, C>::template k_width<C>
                   : 1u;
    }

    /// A control or a key checked as the chain's entry checks it, by the chain's own codes.
    template <typename Chain, typename C>
    void check_length(const C& c, std::size_t frames) noexcept {
        cd::check_always(c.values().size() == frames * width<Chain, C>(),
                         cd::is_key_view<C>::value ? catenae::check::key_length : catenae::check::control_length);
    }

    /// A piece of a control or a key, `n` frames from frame `at`, each frame its width's values.
    template <typename Chain, typename Stage, typename Unit, typename V, std::size_t E>
    auto piece(const catenae::control_view<Stage, Unit, V, E>& c, std::size_t at, std::size_t n) noexcept {
        using view_t        = catenae::control_view<Stage, Unit, V, E>;
        constexpr std::size_t w = width<Chain, view_t>();
        return catenae::control_view<Stage, Unit, V, catenae::dynamic_extent>(c.values().subspan(at * w, n * w));
    }

    /// The queue of index `I`'s front, its frame in the call and whether it is late, folded into the
    /// earliest so far; the lower index first at one frame (6.4).
    template <std::size_t I, std::size_t... Caps>
    void scan(sources<Caps...>& src, std::uint32_t first, std::uint32_t latency, std::size_t frames, std::size_t done,
              std::size_t& which, std::size_t& at, bool& late) noexcept {
        constexpr std::size_t caps[] = {Caps...};
        const midi_queue<caps[I]> q{};
        const stamped* s = q.front(*std::get<I>(src.queues));
        if (s == nullptr) {
            return;
        }
        const auto d = static_cast<std::int32_t>(s->stamp + latency - first);
        if (d >= static_cast<std::int32_t>(frames)) {
            return; // due at or after the call's end
        }
        // A frame already passed, before the call or before where it has reached, is applied where
        // the call stands and counted late (M8): a stamp can fall below the one before it, a call
        // having begun late (4.5).
        const bool        passed = d < static_cast<std::int32_t>(done);
        const std::size_t f      = passed ? done : static_cast<std::size_t>(d);
        if (which == sizeof...(Caps) || f < at) {
            which = I;
            at    = f;
            late  = passed;
        }
    }

    template <std::size_t... Caps, std::size_t... Is>
    void earliest(sources<Caps...>& src, std::uint32_t first, std::uint32_t latency, std::size_t frames,
                  std::size_t done, std::size_t& which, std::size_t& at, bool& late,
                  std::index_sequence<Is...>) noexcept {
        (scan<Is>(src, first, latency, frames, done, which, at, late), ...);
    }

    template <std::size_t I, std::size_t... Caps, typename Handle>
    void take(sources<Caps...>& src, std::size_t which, std::size_t at, Handle& handle) noexcept {
        if constexpr (I < sizeof...(Caps)) {
            if (which == I) {
                constexpr std::size_t caps[] = {Caps...};
                const midi_queue<caps[I]> q{};
                const stamped* s = q.front(*std::get<I>(src.queues));
                handle(s->what, at);
                q.pop(*std::get<I>(src.queues));
                return;
            }
            take<I + 1>(src, which, at, handle);
        }
    }

    /// The call, checked once at its entry as the chain's `process` checks it (M23), then split.
    template <typename Chain, typename State, typename Workspace, std::size_t... Caps, typename Handle,
              typename... Cs>
    std::size_t split(const Chain& chain, State& st, Workspace& ws, typename Chain::input_port::input_view in,
                      typename Chain::output_port::output_view out, sources<Caps...>& src, std::uint32_t ticks, Handle& handle,
                      const Cs&... cs) noexcept {
        using in_views  = cd::views<typename Chain::input_port>;
        using out_views = cd::views<typename Chain::output_port>;
        cd::check_always(in_views::whole(in), catenae::check::input_not_whole_frames);
        const std::size_t frames = in_views::frames(in);
        (check_length<Chain>(cs, frames), ...);
        cd::check_always(out_views::frames(out) >= Chain::max_outputs_for(frames), catenae::check::output_too_small);
        const frame_clock&  clock   = *src.clock;
        const std::uint32_t latency = clock.design().latency_frames;
        cd::check_always(frames <= latency, call_above_latency);
        const std::uint32_t first = clock.begin(*src.clock_state, ticks);
        constexpr std::size_t n_queues = sizeof...(Caps);
        std::size_t done    = 0;
        std::size_t written = 0;
        for (;;) {
            std::size_t which = n_queues;
            std::size_t at    = frames;
            bool        late  = false;
            earliest(src, first, latency, frames, done, which, at, late, std::index_sequence_for<decltype(Caps)...>{});
            if (at > done) {
                const std::size_t n = at - done;
                // The chain's trusted run over each piece: the whole call was checked above.
                written += chain.process(st, ws, in_views::slice(in, done, n),
                                         out_views::slice(out, written, out_views::frames(out) - written),
                                         piece<Chain>(cs, done, n)...);
                done = at;
            }
            if (which == n_queues) {
                break;
            }
            src.late += late ? 1u : 0u;
            take<0>(src, which, at, handle);
        }
        clock.end(*src.clock_state, static_cast<std::uint32_t>(frames));
        return written;
    }

} // namespace detail

/// A chain's call split at each packet due in it; `handle(packet, frame)` is called between the
/// pieces, `frame` the packet's within the call. It takes, checks and returns what the chain's
/// `process` does (M23): its input and output as `process` takes them, containers and a planar
/// chain's channels among them, viewed as of dynamic extent (M18); the whole call checked once at
/// its entry by the chain's own codes, and a call longer than the clock's latency refused (M24);
/// each control and key cut by its own values a frame; and nothing returned where `process` returns
/// nothing, a fixed extent through a frame-synchronous chain (CAT-CHAIN-015), else the frames
/// written. `ticks` is the counter when the buffer began. Due: a packet whose stamp and latency
/// fall at or before the call's last frame; one whose frame has passed, before the call or before
/// where it has reached, is applied where the call stands and counted late. The handler does not
/// touch the queues, which the helper alone drains.
template <typename Chain, typename State, typename Workspace, typename In, typename Out, std::size_t... Caps,
          typename Handle, typename... Cs>
decltype(auto) play(const Chain& chain, State& st, Workspace& ws, const In& in, Out&& out, sources<Caps...>& src,
                    std::uint32_t ticks, Handle&& handle, const Cs&... cs) noexcept {
    static_assert(Chain::input_group == 1,
                  "sketch: play splits a call at a packet's frame, so its chain must take any count of frames: a "
                  "chain whose input_group is above 1 cannot be played (M18)");
    using out_t = std::remove_reference_t<Out>;
    constexpr bool fixed = detail::fixed_extent<std::remove_const_t<In>>::value
                           && detail::fixed_extent<std::remove_const_t<out_t>>::value;
    if constexpr (fixed) {
        // Every size checked by the compiler, as the chain's fixed entry checks it.
        constexpr std::size_t n_in  = detail::fixed_extent<std::remove_const_t<In>>::values;
        constexpr std::size_t n_out = detail::fixed_extent<std::remove_const_t<out_t>>::values;
        static_assert(n_in % Chain::input_port::values_per_frame == 0, "sketch: a fixed input of whole frames");
        static_assert(n_out >= Chain::max_outputs_for(n_in / Chain::input_port::values_per_frame)
                                   * Chain::output_port::values_per_frame,
                      "sketch: a fixed output with room for what the input writes");
        static_cast<void>(detail::split(chain, st, ws, detail::in_view_of<Chain>(in), detail::out_view_of<Chain>(out),
                                        src, ticks, handle, cs...));
    }
    else {
        return detail::split(chain, st, ws, detail::in_view_of<Chain>(in), detail::out_view_of<Chain>(out), src,
                             ticks, handle, cs...);
    }
}

} // namespace sketch

#endif // MIDI_SKETCH_H
