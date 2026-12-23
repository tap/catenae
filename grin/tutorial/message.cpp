// Copyright 2026 Timothy Place
#include <cstdio>
#include <cstring>

#include "grin/osc.h"

int main() {
    // ANCHOR: encode
    constexpr grin::byte address[] = "/synth/gain";
    const grin::bytes    path{address, sizeof address - 1};
    const grin::argument half{'f', 0x3f000000U, {}};
    grin::byte           buffer[32]{};
    grin::bytes          packet{};
    if (!grin::encode({buffer, sizeof buffer}, path, &half, 1, packet)) {
        return 1;
    }
    // ANCHOR_END: encode

    constexpr grin::byte expected[] = {'/', 's', 'y', 'n', 't', 'h', '/',  'g', 'a', 'i',
                                       'n', 0,   ',', 'f', 0,   0,   0x3f, 0,   0,   0};
    if (packet.size != sizeof expected || std::memcmp(packet.data, expected, sizeof expected) != 0) {
        return 2;
    }
    // ANCHOR: decode
    grin::message received{};
    if (!grin::decode(packet, received)) {
        return 3;
    }
    grin::arguments fields{received};
    grin::argument  first{};
    if (received.tags.size != 1 || !fields.next(first) || first.tag != 'f') {
        return 4;
    }
    // ANCHOR_END: decode
    if (received.path.size != path.size || std::memcmp(received.path.data, path.data, path.size) != 0
        || first.bits != half.bits) {
        return 5;
    }
    std::fwrite(received.path.data, 1, received.path.size, stdout);
    std::printf(" ,%c 0x%08lx (%zu bytes)\n", first.tag, static_cast<unsigned long>(first.bits), packet.size);
    return 0;
}
