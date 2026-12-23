// Copyright 2026 Timothy Place
#include <cstdio>

#include "grin/lookup.h"
#include "grin/space.h"

namespace {
    // ANCHOR: catalogue
    constexpr auto editable = grin::access::read | grin::access::write | grin::access::observe;
    constexpr auto gain     = grin::leaf("gain", "f", grin::operation::parameter, editable);
    constexpr auto channels = grin::indexed<3>("channel", 9, gain);

    constexpr grin::declared<channels>  mixer{};
    constexpr grin::lookup<mixer.count> index_by_path{mixer.nodes.data()};
    // ANCHOR_END: catalogue

    template <std::size_t N>
    bool make_message(const grin::byte (&path)[N], grin::storage wire, grin::message& decoded) {
        const grin::argument value{'f', 0x3f000000U, {}};
        grin::bytes          packet{};
        return grin::encode(wire, {path, N - 1}, &value, 1, packet) && grin::decode(packet, decoded);
    }
} // namespace


int main() {
    constexpr grin::byte all[] = "/channel/*/gain";
    grin::byte           wire[32]{};
    grin::message        message{};
    // ANCHOR: local
    using middle = grin::writer_for<channels, 1>;
    grin::bytes packet{};
    if (!middle::write({wire, sizeof wire}, packet, 0.5F) || !grin::decode(packet, message)) {
        return 1;
    }
    // ANCHOR_END: local

    // ANCHOR: literal
    std::size_t   slot{};
    grin::matches hit{&slot, 1, 0};
    if (grin::resolve(mixer.nodes.data(), mixer.count, message, hit) != grin::resolution::ok || hit.used != 1
        || slot != 1) {
        return 2;
    }
    slot = mixer.count;
    if (index_by_path.find(message, hit) != grin::resolution::ok || hit.used != 1 || slot != 1) {
        return 3;
    }
    // ANCHOR_END: literal
    std::printf("Channel 10 occupies slot %zu.\n", slot);

    if (!make_message(all, {wire, sizeof wire}, message)) {
        return 4;
    }
    // ANCHOR: wildcard
    std::size_t   slots[] = {99, 99, 99};
    grin::matches group{slots, 2, 0};
    if (index_by_path.find(message, group) != grin::resolution::full) {
        return 5;
    }
    if (group.used || slots[0] != 99 || slots[1] != 99) {
        return 6;
    }
    group.capacity = mixer.count;
    if (index_by_path.find(message, group) != grin::resolution::ok || group.used != 3) {
        return 7;
    }
    // ANCHOR_END: wildcard
    if (slots[0] != 0 || slots[1] != 1 || slots[2] != 2) {
        return 8;
    }
    std::printf("Two slots leave the result untouched. Three give %zu %zu %zu.\n", slots[0], slots[1], slots[2]);
}
