/// @file midi.h
/// @brief MIDI's packets, the MIDI queue's slot, `byte_parser` and `translator`.
///
/// A Universal MIDI Packet (`packet`) is up to four words, its message type in the first word's
/// top four bits and its group in the next four. `byte_parser` turns MIDI 1.0's byte stream, a
/// UART's, into packets of the MIDI 1.0 protocol: message type 1 for system common and real-time,
/// 2 for channel voice and 3 for SysEx in pieces of up to six bytes, by MIDI 1.0's rules of
/// running status, real-time bytes inside a message and a status that cuts one short.
/// `translator` turns a packet of type 2 into the MIDI 2.0 protocol's type 4 by Appendix D.3 of
/// M2-104-UM version 1.1.2, values taken up by its Min-Center-Max scaling (`min_center_max`), a
/// bank held for a program change and the controllers of an RPN or NRPN gathered into one message;
/// every other packet passes as it is. Each runs where the bytes arrive, in a receive interrupt,
/// and gives at most two packets a byte and one a packet: `parse` and `translate` are compiled
/// once (`src/midi.cpp`) and write them, and `feed` calls a function with each. A packet and the
/// frame clock's stamp make the MIDI queue's slot (`stamped`), 20 bytes whatever the packet's
/// size.
///
/// It assumes that a translation's state is given the packets of one group: `translate` finds its
/// state by a packet's channel and does not read its group, so a caller whose packets are of
/// several groups holds a state for each. A SysEx is several slots of the queue, and a full queue
/// drops the slots that arrive: where they are one SysEx's end and the next one's start, what is
/// left is a start, continues and an end, well formed, that are neither message. The queue's
/// `dropped` moves when the drop happens and the packets either side of it are taken later, so
/// the count read as such a message's start is handled and again at its end can be the same. A
/// handler that gathers SysEx reads `dropped` at each packet while it is the front, before its
/// `pop`, as a handler of `play` is given it, and where the count differs from its reading at the
/// packet before, or at its first packet from 0, the count of a queue at rest, it discards the
/// message it is gathering and each one that starts at that packet or among the `Capacity` - 1
/// taken after it. That is the queue's rule for a message of several items, the count modulo 2^32.
///
/// | Contract    |                                                                                             |
/// |-------------|---------------------------------------------------------------------------------------------|
/// | Parser      | MIDI 1.0's bytes to types 1, 2 and 3, at most two packets a byte; its state 14 bytes        |
/// | Real-time   | F8 and above sent at once, inside a message or SysEx; F9 and FD dropped                     |
/// | Status      | 80 to EF the running status; F1 to F7 clear it; a status cuts a message short               |
/// | SysEx       | pieces of six: complete, start, continue, end, the last held until it ends                  |
/// | Group       | the parser's design's, 0 to 15; `from_spec` refuses a larger one (`invalid_argument`)       |
/// | Translation | type 2 to type 4 by M2-104-UM 1.1.2's D.3, other types passed; its state 160 bytes          |
/// | Scaling     | Min-Center-Max (D.1.3), one bit's 1 to all bits set (M2-115-U 3.3)                          |
/// | Parameters  | an RPN of index 0 to 31 by zero extension (M2-115-U 4.1), every other by Min-Center-Max     |
/// | Held        | CC 0 and 32 for a program change; CC 6 and 98 to 101 until a message is whole               |
/// | One group   | a translation's state is one group's; given two, one completes what the other half gathered |
/// | Limits      | a CC 6 with no CC 38 is sent with the next CC 6, CC 38 or number, without bound;            |
/// |             | a full queue can drop one SysEx's end and the next one's start: a whole message, neither    |
///
/// Its requirements, @reqref{CAT-MIDI-001} to @reqref{CAT-MIDI-013}, are in
/// `requirements/midi.sdoc`, its limits @reqref{CAT-MIDI-012} and @reqref{CAT-MIDI-013}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_MIDI_H
#define CATENAE_MIDI_H

#include <array>
#include <cstddef>
#include <cstdint>

#include "catenae/expected.h"
#include "catenae/namespace.h"
#include "catenae/queue.h"
#include "catenae/with.h"

CATENAE_BEGIN_NAMESPACE


/// A Universal MIDI Packet: its message type in its first word's top four bits, which fixes its
/// size, and its group in the next four; the words it does not use are zero.
struct packet {
    std::array<std::uint32_t, 4> words; ///< its words, the first first

    /// Its message type, 0 to 15.
    constexpr std::uint32_t message_type() const noexcept {
        return words[0] >> 28u;
    }

    /// Its group, 0 to 15.
    constexpr std::uint32_t group() const noexcept {
        return (words[0] >> 24u) & 0xFu;
    }
};


/// The words in a packet of `message_type`, M2-104-UM's Table 4.
constexpr std::uint32_t packet_words(std::uint32_t message_type) noexcept {
    constexpr std::array<std::uint8_t, 16> sizes = {1, 1, 1, 2, 2, 4, 1, 1, 2, 2, 2, 3, 3, 4, 4, 4};
    return sizes[message_type & 0xFu];
}


/// A slot of the MIDI queue: a packet and the frame the frame clock stamped it with.
struct stamped {
    packet        what;  ///< the packet
    std::uint32_t stamp; ///< the frame it arrived in
};


/// The MIDI queue: stamped packets, `Capacity` of them, from one producer to the audio thread.
template <std::size_t Capacity>
using midi_queue = queue<stamped, Capacity>;


/// M2-104-UM D.1.3's Min-Center-Max scaling of `value` from `from_bits` bits to `to_bits`, 1 to 31
/// and `from_bits` to 32: a value at or below the centre shifted up, one above it with the bits
/// below its top one repeated to fill those below, so the largest is the largest. One bit has no
/// bits to repeat, and by M2-115-U's 3.3 its 1 is all of `to_bits` bits set and its 0 is 0.
constexpr std::uint32_t min_center_max(std::uint32_t value, std::uint32_t from_bits, std::uint32_t to_bits) noexcept {
    if (from_bits == 1u) {
        return value != 0u ? 0xFFFFFFFFu >> (32u - to_bits) : 0u;
    }
    const std::uint32_t scale_bits = to_bits - from_bits;
    std::uint32_t       shifted    = value << scale_bits;
    const std::uint32_t center     = 1u << (from_bits - 1u);
    if (value <= center) {
        return shifted;
    }
    const std::uint32_t repeat_bits = from_bits - 1u;
    std::uint32_t       repeat      = value & ((1u << repeat_bits) - 1u);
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


/// The parser's design, which is its spec: the group its packets carry.
struct byte_parser_design {
    std::uint32_t group; ///< 0 to 15, the first by default

    /// A copy with this `group`.
    constexpr byte_parser_design with_group(std::uint32_t value) const noexcept {
        return with(*this, &byte_parser_design::group, value);
    }
};


/// What the parser remembers between bytes: plain storage, all zero at rest.
struct byte_parser_state {
    std::uint8_t status;        ///< the running status, or the system common message gathered; 0 none
    std::uint8_t needed;        ///< the data bytes the message gathered takes
    std::uint8_t data[2];       ///< those gathered
    std::uint8_t in_sysex;      ///< 1 inside SysEx
    std::uint8_t sysex_started; ///< 1 once its first piece is sent
    std::uint8_t sysex_count;   ///< the bytes held for its next piece
    std::uint8_t sysex[6];      ///< those bytes
    std::uint8_t gathered;      ///< the data bytes gathered of the message
};


/// MIDI 1.0's byte stream to packets of the MIDI 1.0 protocol, message types 1, 2 and 3.
class byte_parser {
  public:
    using design_type = byte_parser_design; ///< what configures it

    /// The parser of the first group.
    constexpr byte_parser() noexcept = default;

    /// The parser of `d`'s group, its low four bits; `from_spec` refuses a group above 15.
    explicit constexpr byte_parser(const byte_parser_design& d) noexcept
    : m_design{d.group & 0xFu} {}

    /// The parser of `d`, or `invalid_argument` for a group above 15, which would reach a
    /// packet's message type.
    static constexpr expected<byte_parser, status> from_spec(const byte_parser_design& d) noexcept {
        if (d.group > 15u) {
            return unexpected(status::invalid_argument);
        }
        return byte_parser(d);
    }

    /// Its design.
    constexpr const byte_parser_design& design() const noexcept {
        return m_design;
    }

    /// One byte: writes the packets it completes to `out`, in order, and returns how many, 0 to 2.
    std::uint32_t parse(byte_parser_state& st, std::uint8_t byte, std::array<packet, 2>& out) const noexcept;

    /// One byte: calls `emit` with each packet it completes, in order, at most two.
    template <typename Emit>
    void feed(byte_parser_state& st, std::uint8_t byte, Emit&& emit) const noexcept {
        std::array<packet, 2> out;
        const std::uint32_t   count = parse(st, byte, out);
        for (std::uint32_t i = 0; i < count; ++i) {
            emit(out[i]);
        }
    }

  private:
    byte_parser_design m_design{0u};
};


/// What the translation remembers of one group's sixteen channels: plain storage, all zero at rest.
struct translator_state {
    /// One channel's.
    struct channel {
        std::uint8_t param_msb;  ///< the parameter number's MSB, CC 101 or 99
        std::uint8_t param_lsb;  ///< its LSB, CC 100 or 98
        std::uint8_t param_kind; ///< 0 none, 1 registered (CC 101 and 100), 2 assignable (CC 99 and 98)
        std::uint8_t param_have; ///< bit 0 its MSB has come, bit 1 its LSB
        std::uint8_t data_msb;   ///< the latest CC 6
        std::uint8_t data_valid; ///< 1 once a CC 6 has come for this number, until the number changes
        std::uint8_t data_held;  ///< 1 while a CC 6 has come that no message has carried
        std::uint8_t bank_msb;   ///< the latest CC 0
        std::uint8_t bank_lsb;   ///< the latest CC 32, or 0 after a CC 0
        std::uint8_t bank_valid; ///< 1 once CC 0 or 32 has come
    };

    std::array<channel, 16> channels; ///< channel n's at n
};


/// Packets of the MIDI 1.0 protocol's channel voice, type 2, to the MIDI 2.0 protocol's, type 4,
/// by Appendix D.3 of M2-104-UM version 1.1.2; every other packet passed as it is. It keeps a
/// packet's group and does not read it: a state is one group's, and a caller whose packets are of
/// several groups holds a state for each. One state given two groups completes on one group the
/// RPN, the NRPN or the bank that the other half gathered.
class translator {
  public:
    /// One packet: writes what it becomes to `out` and returns true, or returns false where it is
    /// held (a bank, a parameter number or its value) or is not a message.
    bool translate(translator_state& st, const packet& in, packet& out) const noexcept;

    /// One packet: calls `emit` with what it becomes, if anything.
    template <typename Emit>
    void feed(translator_state& st, const packet& in, Emit&& emit) const noexcept {
        packet out;
        if (translate(st, in, out)) {
            emit(out);
        }
    }
};


CATENAE_END_NAMESPACE

#endif // CATENAE_MIDI_H
