// Copyright 2026 Timothy Place
#include "grin/framing.h"

#include <cstdio>

#include "grin/interface.h"
#include "grin/prepared.h"

namespace {
    constexpr grin::byte gain_path[] = "/gain";
    using gain                       = grin::prepared<gain_path, 'f'>;

    // One service opportunity. The link accepts at most the offered byte count.
    // ANCHOR: pump
    bool transfer(grin::transmission& writer, grin::framer& reader, std::size_t room, grin::bytes expected) {
        if (!room) {
            return writer.consume(0);
        }
        const auto n    = room < writer.pending.size ? room : writer.pending.size;
        const auto next = reader.advance({writer.pending.data, n});
        if (!next.consumed || !writer.consume(next.consumed)) {
            return false;
        }
        if (next.state == grin::progress::more) {
            return writer.pending.size != 0;
        }
        grin::message decoded{};
        return next.state == grin::progress::packet && !writer.pending.size && grin::decode(next.packet, decoded)
               && grin::equal(next.packet, expected);
    }
    // ANCHOR_END: pump
} // namespace


int main() {
    // ANCHOR: frame
    grin::byte  data[gain::size]{};
    grin::byte  wire[2 * gain::size + 2]{};
    grin::bytes packet{}, framed{};
    if (!gain::write({data, sizeof data}, 0x3fc0db01U, packet)
        || !grin::frame(grin::framing::slip, packet, {wire, sizeof wire}, framed)) {
        return 1;
    }
    // ANCHOR_END: frame
    if (framed.size != 20 || wire[14] != 0xdb || wire[15] != 0xdc) {
        return 2;
    }

    // ANCHOR: reader
    grin::byte   scratch[gain::size]{};
    grin::framer reader{};
    reader.mode   = grin::framing::slip;
    reader.buffer = {scratch, sizeof scratch};
    // ANCHOR_END: reader

    // ANCHOR: split
    grin::transmission writer{};
    if (!writer.start(framed) || !transfer(writer, reader, 15, packet)) {
        return 3;
    }
    const auto tail = writer.pending;
    if (tail.size != 5 || !transfer(writer, reader, 0, packet) || writer.pending.data != tail.data
        || writer.pending.size != tail.size) {
        return 4;
    }
    if (!transfer(writer, reader, tail.size, packet) || writer.pending.size) {
        return 5;
    }
    // ANCHOR_END: split
    std::printf("%zu OSC bytes, %zu SLIP bytes. After a stall, %zu bytes remain. One packet decoded.\n", packet.size,
                framed.size, tail.size);
}
