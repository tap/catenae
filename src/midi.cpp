/// @file midi.cpp
/// @brief The byte parser and the translation into the MIDI 2.0 protocol (catenae/midi.h).
//
// Copyright 2026 Timothy Place
//
// The parser follows MIDI 1.0's byte stream (The Complete MIDI 1.0 Detailed Specification, pp. 5
// and 6 and Appendix A-2's rules, SysEx on pp. 26 to 30) and M2-104-UM's packets of types 1, 2
// and 3 (D.3.7 for SysEx); the translation is M2-104-UM's Appendix D.3, with D.1.3's scaling and
// M2-115-U 4.1's zero extension for an RPN of index 0 to 31. M2-104-UM is followed at version
// 1.1.2, whose D.3.1 gives a Note On of velocity 0 a Note Off of velocity 0x8000 where version
// 1.1.1's gave one of velocity 0; M2-115-U at version 1.0.1.

#include "catenae/midi.h"

#include <array>
#include <cstdint>

CATENAE_BEGIN_NAMESPACE


namespace {

    /// Where a byte's packets go: `out`, counted.
    struct parsed {
        std::array<packet, 2>& out;
        std::uint32_t          count;

        void add(std::uint32_t w0, std::uint32_t w1) noexcept {
            out[count] = packet{{w0, w1, 0u, 0u}};
            ++count;
        }
    };

    /// The data bytes a channel status takes: one for C0 and D0, two for the rest.
    std::uint8_t data_bytes(std::uint8_t status) noexcept {
        const auto kind = static_cast<std::uint8_t>(status & 0xF0u);
        return (kind == 0xC0u || kind == 0xD0u) ? 1u : 2u;
    }

    /// The SysEx bytes held as a packet of type 3 of `kind`: 0 complete, 1 start, 2 continue, 3 end.
    void send_sysex(byte_parser_state& st, std::uint32_t group, std::uint32_t kind, parsed& p) noexcept {
        const std::uint32_t                count  = st.sysex_count;
        std::uint32_t                      w0     = 0x30000000u | group | (kind << 20u) | (count << 16u);
        std::uint32_t                      w1     = 0u;
        const std::array<std::uint32_t, 6> shifts = {8u, 0u, 24u, 16u, 8u, 0u};
        for (std::uint32_t i = 0; i < count; ++i) {
            const std::uint32_t b = static_cast<std::uint32_t>(st.sysex[i]) << shifts[i];
            if (i < 2u) {
                w0 |= b;
            }
            else {
                w1 |= b;
            }
        }
        p.add(w0, w1);
        st.sysex_started = 1u;
        st.sysex_count   = 0u;
    }

    /// A system common status, F1 to F7: each clears running status (A-2, rule 3; p. 26 for F7).
    void system_common(byte_parser_state& st, std::uint32_t group, std::uint8_t byte, parsed& p) noexcept {
        st.status   = 0u;
        st.needed   = 0u;
        st.gathered = 0u;
        switch (byte) {
        case 0xF1u: // MIDI time code quarter frame
        case 0xF3u: // song select
            st.status = byte;
            st.needed = 1u;
            break;
        case 0xF2u: // song position pointer
            st.status = byte;
            st.needed = 2u;
            break;
        case 0xF6u: // tune request
            p.add(0x10000000u | group | (0xF6u << 16u), 0u);
            break;
        default: // F4 and F5, undefined, and F7 with no SysEx open: dropped
            break;
        }
    }

    /// A status byte below F8.
    void status_byte(byte_parser_state& st, std::uint32_t group, std::uint8_t byte, parsed& p) noexcept {
        if (st.in_sysex != 0u) {
            // Any status but real-time ends SysEx (p. 29), F7 its own end.
            send_sysex(st, group, st.sysex_started != 0u ? 3u : 0u, p);
            st.in_sysex = 0u;
            if (byte == 0xF7u) {
                return;
            }
        }
        if (byte == 0xF0u) {
            st.in_sysex      = 1u;
            st.sysex_started = 0u;
            st.sysex_count   = 0u;
            st.status        = 0u;
            st.needed        = 0u;
            return;
        }
        if (byte >= 0xF0u) {
            system_common(st, group, byte, p);
            return;
        }
        // A channel status: the running status, cutting short any message before it (p. 5).
        st.status   = byte;
        st.needed   = data_bytes(byte);
        st.gathered = 0u;
    }

    /// A data byte.
    void data_byte(byte_parser_state& st, std::uint32_t group, std::uint8_t byte, parsed& p) noexcept {
        if (st.in_sysex != 0u) {
            if (st.sysex_count == 6u) {
                send_sysex(st, group, st.sysex_started != 0u ? 2u : 1u, p); // continue, or start
            }
            st.sysex[st.sysex_count] = byte;
            ++st.sysex_count;
            return;
        }
        if (st.status == 0u) {
            return; // no status to run: dropped (p. 6)
        }
        st.data[st.gathered] = byte;
        ++st.gathered;
        if (st.gathered < st.needed) {
            return;
        }
        const std::uint32_t d0   = st.data[0];
        const std::uint32_t d1   = st.needed == 2u ? st.data[1] : 0u;
        const bool          sys  = st.status >= 0xF0u;
        const std::uint32_t type = sys ? 0x10000000u : 0x20000000u;
        p.add(type | group | (static_cast<std::uint32_t>(st.status) << 16u) | (d0 << 8u) | d1, 0u);
        st.gathered = 0u;
        if (sys) {
            st.status = 0u; // a system common message is no running status
        }
    }

} // namespace


std::uint32_t byte_parser::parse(byte_parser_state& st, std::uint8_t byte, std::array<packet, 2>& out) const noexcept {
    parsed              p{out, 0u};
    const std::uint32_t group = (m_design.group & 0xFu) << 24u;
    if (byte >= 0xF8u) {
        // Real-time: anywhere, inside a message or SysEx, which it leaves as they were (pp. 5 and
        // 30). F9 and FD are undefined (p. 6).
        if (byte != 0xF9u && byte != 0xFDu) {
            p.add(0x10000000u | group | (static_cast<std::uint32_t>(byte) << 16u), 0u);
        }
    }
    else if (byte >= 0x80u) {
        status_byte(st, group, byte, p);
    }
    else {
        data_byte(st, group, byte, p);
    }
    return p.count;
}


namespace {

    /// A packet of the translation: words 0 and 1.
    packet message(std::uint32_t w0, std::uint32_t w1) noexcept {
        return packet{{w0, w1, 0u, 0u}};
    }

    /// The gathered RPN or NRPN with this LSB of its value, if its number is whole and not the
    /// null function, 7F 7F.
    bool send_parameter(const translator_state::channel& ch, std::uint32_t head, std::uint32_t lsb,
                        packet& out) noexcept {
        if (ch.param_kind == 0u || ch.param_have != 3u || (ch.param_msb == 0x7Fu && ch.param_lsb == 0x7Fu)) {
            return false;
        }
        const std::uint32_t op    = ch.param_kind == 1u ? 0x2u : 0x3u;
        const std::uint32_t value = (static_cast<std::uint32_t>(ch.data_msb) << 7u) | lsb;
        // An RPN of index (its LSB) 0 to 31 by zero extension, M2-115-U 4.1; any other value by
        // Min-Center-Max, D.3.3.
        const bool          zero_extended = ch.param_kind == 1u && ch.param_lsb < 32u;
        const std::uint32_t wide          = zero_extended ? value << 18u : min_center_max(value, 14u, 32u);
        out = message(head | (op << 20u) | (static_cast<std::uint32_t>(ch.param_msb) << 8u) | ch.param_lsb, wide);
        return true;
    }

    /// CC 98 to 101: a parameter number's byte, ending the message a CC 6 held.
    bool parameter_number(translator_state::channel& ch, std::uint32_t head, std::uint32_t index, std::uint8_t value,
                          packet& out) noexcept {
        bool sent = false;
        if (ch.data_held != 0u) {
            sent         = send_parameter(ch, head, 0u, out); // the last has ended, its LSB 0
            ch.data_held = 0u;
        }
        ch.data_valid           = 0u; // a new number: its CC 6 is to come
        const std::uint8_t kind = index >= 100u ? 1u : 2u;
        if (kind != ch.param_kind) {
            ch.param_have = 0u;
            ch.param_kind = kind;
        }
        if (index == 101u || index == 99u) {
            ch.param_msb = value;
            ch.param_have |= 1u;
        }
        else {
            ch.param_lsb = value;
            ch.param_have |= 2u;
        }
        return sent;
    }

    /// A control change (D.3.3 and D.3.4). CC 0 and 32 are held for a program change, a new CC 0
    /// setting the LSB to 0 (MIDI 1.0 p. 12). CC 6 and 98 to 101 are held; an RPN or NRPN is sent
    /// on a CC 38, on a later CC 6 or on a new number. A CC 6 stays valid until the number changes
    /// (p. 17's rule 6), so a CC 38 alone after it is a fine adjustment (p. 12) and is sent. Every
    /// other controller is sent as itself.
    bool control_change(translator_state::channel& ch, std::uint32_t head, std::uint32_t index, std::uint32_t value,
                        packet& out) noexcept {
        const auto v = static_cast<std::uint8_t>(value);
        switch (index) {
        case 0u:
            ch.bank_msb   = v;
            ch.bank_lsb   = 0u;
            ch.bank_valid = 1u;
            return false;
        case 32u:
            ch.bank_lsb   = v;
            ch.bank_valid = 1u;
            return false;
        case 98u:
        case 99u:
        case 100u:
        case 101u:
            return parameter_number(ch, head, index, v, out);
        case 6u: {
            const bool sent = ch.data_held != 0u && send_parameter(ch, head, 0u, out); // a later CC 6
            ch.data_msb     = v;
            ch.data_valid   = 1u;
            ch.data_held    = 1u;
            return sent;
        }
        case 38u:
            if (ch.data_valid == 0u) {
                return false;
            }
            ch.data_held = 0u;
            return send_parameter(ch, head, value, out);
        default:
            out = message(head | (0xBu << 20u) | (index << 8u), min_center_max(value, 7u, 32u));
            return true;
        }
    }

} // namespace


bool translator::translate(translator_state& st, const packet& in, packet& out) const noexcept {
    if (in.message_type() != 2u) {
        out = in;
        return true;
    }
    const std::uint32_t w    = in.words[0];
    const std::uint32_t op   = (w >> 20u) & 0xFu;
    const std::uint32_t chan = (w >> 16u) & 0xFu;
    const std::uint32_t d0   = (w >> 8u) & 0x7Fu;
    const std::uint32_t d1   = w & 0x7Fu;
    const std::uint32_t head = (w & 0x0F000000u) | 0x40000000u | (chan << 16u); // type 4, the group, the channel
    auto&               ch   = st.channels[chan];
    switch (op) {
    case 0x8u: // note off (D.3.1)
        out = message(head | (0x8u << 20u) | (d0 << 8u), min_center_max(d1, 7u, 16u) << 16u);
        return true;
    case 0x9u: // note on, velocity 0 a note off of velocity 0x8000 (D.3.1 of version 1.1.2)
        out = d1 == 0u ? message(head | (0x8u << 20u) | (d0 << 8u), 0x80000000u)
                       : message(head | (0x9u << 20u) | (d0 << 8u), min_center_max(d1, 7u, 16u) << 16u);
        return true;
    case 0xAu: // poly pressure (D.3.2)
        out = message(head | (0xAu << 20u) | (d0 << 8u), min_center_max(d1, 7u, 32u));
        return true;
    case 0xBu:
        return control_change(ch, head, d0, d1, out);
    case 0xCu: { // program change, carrying the bank held (D.3.4)
        const std::uint32_t valid = ch.bank_valid;
        const std::uint32_t bank  = valid != 0u ? (static_cast<std::uint32_t>(ch.bank_msb) << 8u) | ch.bank_lsb : 0u;
        out                       = message(head | (0xCu << 20u) | valid, (d0 << 24u) | bank);
        return true;
    }
    case 0xDu: // channel pressure (D.3.5)
        out = message(head | (0xDu << 20u), min_center_max(d0, 7u, 32u));
        return true;
    case 0xEu: // pitch bend, its LSB first (D.3.6)
        out = message(head | (0xEu << 20u), min_center_max(d0 | (d1 << 7u), 14u, 32u));
        return true;
    default: // no channel voice message
        return false;
    }
}


CATENAE_END_NAMESPACE
