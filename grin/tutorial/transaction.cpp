// Copyright 2026 Timothy Place
#include "grin/transaction.h"

#include <array>
#include <cstdio>

#include "voice.h"

namespace {
    constexpr grin::byte level_path[] = "/synth/gain";
    constexpr grin::byte pitch_path[] = "/synth/pitch";
    using gain                        = grin::method<level_path, float>;
    using pitch                       = grin::method<pitch_path, float>;
    static_assert(grin::equal(gain::path, synth::controls[0].path));
    static_assert(grin::equal(pitch::path, synth::controls[1].path));
    static_assert(gain::size == 20 && pitch::size == 24);

    // ANCHOR: bundle
    bool send(float hz, grin::storage wire, grin::bytes& packet) {
        grin::byte  a[gain::size]{}, b[pitch::size]{};
        grin::bytes pair[2]{};
        grin::level stack[1]{};
        return gain::write({a, sizeof a}, pair[0], 0.5F) && pitch::write({b, sizeof b}, pair[1], hz)
               && grin::bundle(wire, grin::immediate, pair, 2, {stack, 1}, packet);
    }
    // ANCHOR_END: bundle

    using targets = std::array<grin::parameter_state, synth::voice.count>;

    bool unchanged(const targets& live) {
        for (std::size_t i = 0; i < live.size(); ++i) {
            const auto& target = live[i].target;
            if (target.revision || grin::differs(target.value, synth::controls[i].initial)) {
                return false;
            }
        }
        return true;
    }
} // namespace


int main() {
    targets live{};
    for (std::size_t i = 0; i < live.size(); ++i) {
        live[i].target = {1, 0, synth::controls[i].initial};
    }

    // ANCHOR: inspect
    grin::byte          wire[68]{};
    grin::bytes         packet{};
    grin::level         stack[1]{};
    grin::dated_message items[2]{};
    grin::traversal     parsed{items, 2, 0};
    if (!send(10.F, {wire, sizeof wire}, packet) || !grin::inspect(packet, {stack, 1}, parsed) || parsed.used != 2) {
        return 1;
    }
    // ANCHOR_END: inspect

    // ANCHOR: prepare
    const std::array                      grants{grin::permission{7, true}, grin::permission{7, true}};
    grin::transaction<synth::voice.count> owner{};
    grin::proposal<synth::voice.count>    next{};
    const auto                            prepare = [&](std::size_t budget) {
        return owner.prepare(parsed, synth::controls, grants, live, budget, next);
    };
    if (prepare(2) != grin::admission::invalid || !unchanged(live) || next.changes) {
        return 2;
    }
    // ANCHOR_END: prepare
    std::puts("10 Hz rejected. Both targets unchanged.");

    // ANCHOR: capacity
    if (!send(880.F, {wire, sizeof wire}, packet) || !grin::inspect(packet, {stack, 1}, parsed)) {
        return 3;
    }
    if (prepare(1) != grin::admission::capacity || !unchanged(live) || next.changes) {
        return 4;
    }
    // ANCHOR_END: capacity
    if (packet.size != 68 || parsed.used != 2) {
        return 5;
    }
    std::printf("%zu bytes, %zu messages. One change slot is too few.\n", packet.size, parsed.used);

    // ANCHOR: publish
    if (prepare(2) != grin::admission::ok || next.changes != 2 || !unchanged(live)) {
        return 6;
    }
    if (next.authority != 7 || next.date != grin::immediate) {
        return 7;
    }
    live = next.targets;
    // ANCHOR_END: publish
    const auto level = live[0].target;
    const auto note  = live[1].target;
    if (level.revision != 1 || note.revision != 1 || grin::differs(level.value, 0.5F)
        || grin::differs(note.value, 880.F)) {
        return 8;
    }
    std::printf("Gain %.1f, pitch %.0f Hz. Both targets at revision 1.\n", static_cast<double>(level.value),
                static_cast<double>(note.value));
}
