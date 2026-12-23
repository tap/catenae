// Copyright 2026 Timothy Place
#include "grin/framing.h"
namespace grin {
#if GRIN_AUDIT
    inline namespace audit {
#else
    inline namespace boundary {
#endif
        namespace {
            constexpr byte end_byte    = 192;
            constexpr byte esc         = 219;
            constexpr byte escaped_end = 220;
            constexpr byte escaped_esc = 221;
            constexpr bool allowed(std::size_t n) noexcept {
                return n > 0 && n <= 0x7ffffffcU && n % 4U == 0;
            }
            std::size_t framed_size(framing mode, bytes packet) noexcept {
                std::size_t n = packet.size;
                if (mode == framing::length) {
                    n += 4U;
                }
                if (mode == framing::slip) {
                    n += 2U;
                    for (std::size_t i = 0; i < packet.size; ++i) {
                        if (packet.data[i] == end_byte || packet.data[i] == esc) {
                            ++n;
                        }
                    }
                }
                return n;
            }
        } // namespace
        step framer::advance(bytes input) noexcept {
            if (closed) {
                return {progress::closed, 0, {}};
            }
            if (mode > framing::slip || (input.size && !input.data)) {
                return {progress::invalid, 0, {}};
            }
            if (mode == framing::datagram) {
                if (!allowed(input.size) || input.size > buffer.size) {
                    return {progress::discard, input.size, {}};
                }
                return {progress::packet, input.size, input};
            }
            if (!buffer.data || !buffer.size) {
                return {progress::invalid, 0, {}};
            }
            return mode == framing::length ? length_input(input) : slip_input(input);
        }
        step framer::length_input(bytes input) noexcept {
            for (std::size_t i = 0; i < input.size; ++i) {
                const byte c = input.data[i];
                if (header < 4) {
                    expected = (expected << 8U) | c;
                    ++header;
                    if (header == 4 && (!allowed(expected) || expected > buffer.size)) {
                        closed = true;
                        return {progress::closed, i + 1U, {}};
                    }
                    continue;
                }
                buffer.data[used++] = c;
                if (used == expected) {
                    const bytes b{buffer.data, used};
                    used     = 0;
                    expected = 0;
                    header   = 0;
                    return {progress::packet, i + 1U, b};
                }
            }
            return {progress::more, input.size, {}};
        }

        void framer::slip_byte(byte c) noexcept {
            if (dropping) {
                return;
            }
            if (escape) {
                escape = false;
                if (c == escaped_end) {
                    c = end_byte;
                }
                else if (c == escaped_esc) {
                    c = esc;
                }
                else {
                    dropping = true;
                    return;
                }
            }
            else if (c == esc) {
                escape = true;
                return;
            }
            if (used >= buffer.size) {
                dropping = true;
                return;
            }
            buffer.data[used++] = c;
        }
        step framer::slip_input(bytes input) noexcept {
            for (std::size_t i = 0; i < input.size; ++i) {
                const byte c = input.data[i];
                if (c == end_byte) {
                    const auto n    = used;
                    const bool lost = dropping || escape || (n && !allowed(n));
                    used            = 0;
                    escape          = false;
                    dropping        = false;
                    if (lost) {
                        return {progress::discard, i + 1U, {}};
                    }
                    if (n) {
                        return {progress::packet, i + 1U, {buffer.data, n}};
                    }
                    continue;
                }
                slip_byte(c);
            }
            return {progress::more, input.size, {}};
        }

        result frame(framing mode, bytes packet, storage output, bytes& out) noexcept {
            if (mode > framing::slip) {
                return {fault::unsupported, 0};
            }
            if (!packet.data || (!output.data && output.size)) {
                return {fault::invalid_storage, 0};
            }
            if (!allowed(packet.size)) {
                return {fault::malformed, 0};
            }
            const auto n = framed_size(mode, packet);
            if (n > output.size) {
                return {fault::no_space, n};
            }
            std::size_t j = 0;
            if (mode == framing::length) {
                for (unsigned i = 0; i < 4; ++i) {
                    output.data[j++] = static_cast<byte>(packet.size >> (24U - 8U * i));
                }
            }
            if (mode == framing::slip) {
                output.data[j++] = end_byte;
            }
            for (std::size_t i = 0; i < packet.size; ++i) {
                const byte c = packet.data[i];
                if (mode == framing::slip && (c == end_byte || c == esc)) {
                    output.data[j++] = esc;
                    output.data[j++] = c == end_byte ? escaped_end : escaped_esc;
                }
                else {
                    output.data[j++] = c;
                }
            }
            if (mode == framing::slip) {
                output.data[j++] = end_byte;
            }
            out = {output.data, j};
            return {};
        }
    } // inline namespace
} // namespace grin
