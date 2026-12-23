// Copyright 2026 Timothy Place
#include <cstdio>

#include "grin/events.h"

int main() {
    // ANCHOR: clocks
    constexpr grin::time_tag base = grin::time_tag{100} << 32U;
    constexpr grin::mapping  map{base, {0, 7}, 48000, 200};
    constexpr grin::arrival  arrived{3, 7};
    constexpr auto           live  = grin::at(grin::immediate, map, arrived, 64);
    constexpr auto           dated = grin::at(base + (grin::time_tag{1} << 23U), map, arrived, 64);
    static_assert(live.code == grin::timing::ok && live.due.frame == 67);
    static_assert(dated.code == grin::timing::ok && dated.due.frame == 94);
    // ANCHOR_END: clocks

    // ANCHOR: prepare
    using timeline = grin::window<grin::word, 2, 0>;
    timeline queue{};
    queue.pending.start  = {64, 7};
    queue.pending.frames = 64;
    timeline::plan plan{};
    if (queue.commit(dated.due, 0, 2) != grin::timing::ok || queue.commit(live.due, 0, 1) != grin::timing::ok
        || queue.seal(plan) != grin::timing::ok) {
        return 1;
    }
    // ANCHOR_END: prepare
    // ANCHOR: play
    unsigned   calls = 0;
    unsigned   offsets[2]{};
    const auto apply = [&](grin::word offset, grin::word event) noexcept {
        if (calls < 2 && event == calls + 1U) {
            offsets[calls] = offset;
        }
        ++calls;
    };
    if (timeline::visit(plan, {64, 7}, 64, apply) != grin::timing::ok || calls != 2 || offsets[0] != 3
        || offsets[1] != 30) {
        return 2;
    }
    if (timeline::visit(plan, {64, 8}, 64, apply) != grin::timing::stale || calls != 2) {
        return 3;
    }
    // ANCHOR_END: play
    std::printf("Frames %u and %u. Block offsets %u and %u. Old plan refused after reset.\n", 64U + offsets[0],
                64U + offsets[1], offsets[0], offsets[1]);
}
