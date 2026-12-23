// Copyright 2026 Timothy Place
#include <cstdio>

#include "grin/prepared.h"
#include "grin/schema.h"

namespace {
    // ANCHOR: fixed
    constexpr grin::byte gain_path[] = "/gain";
    using gain                       = grin::prepared<gain_path, 'f'>;
    static_assert(gain::size == 16);
    // ANCHOR_END: fixed
} // namespace


int main() {
    // ANCHOR: dynamic
    constexpr grin::word half = 0x3f000000U;
    const grin::argument value{'f', half, {}};
    grin::byte           first[gain::size]{};
    grin::bytes          general{};
    if (!grin::encode({first, sizeof first}, {gain_path, sizeof gain_path - 1}, &value, 1, general)) {
        return 1;
    }
    // ANCHOR_END: dynamic

    // ANCHOR: write
    grin::byte  second[gain::size]{};
    grin::bytes packet{};
    if (!gain::write({second, sizeof second}, half, packet)) {
        return 2;
    }
    // ANCHOR_END: write
    constexpr grin::byte expected[] = {'/', 'g', 'a', 'i', 'n', 0, 0, 0, ',', 'f', 0, 0, 0x3f, 0, 0, 0};
    if (packet.data != second || !grin::equal(packet, {expected, sizeof expected}) || !grin::equal(general, packet)) {
        return 3;
    }

    // ANCHOR: fail
    const auto failed = gain::write({second, sizeof second - 1}, 0U, packet);
    if (failed.code != grin::fault::no_space || failed.offset != sizeof second) {
        return 4;
    }
    // ANCHOR_END: fail
    if (packet.data != second || !grin::equal(general, packet)) {
        return 5;
    }
    // ANCHOR: typed
    using level = grin::method<gain_path, float>;
    grin::byte  third[level::size]{};
    grin::bytes typed{};
    if (!level::write({third, sizeof third}, typed, 0.5F) || !grin::equal(typed, packet)) {
        return 6;
    }
    // ANCHOR_END: typed
    std::printf("Three encoders agree on %zu bytes. Short write needs %zu. Previous packet intact.\n", packet.size,
                failed.offset);
}
