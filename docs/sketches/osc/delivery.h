// Copyright 2026 Timothy Place
#pragma once
#include "wire.h"

namespace sketch {
// Producer only. One synchronized era, future horizon of 8 seconds, ceil to frame.
inline bool convert(tick anchor, tick stamp, tick frame, word rate, tick& due) noexcept {
    if (!rate || rate > 192000 || stamp == 1 || stamp < anchor) return false;
    const tick delta = stamp - anchor;
    if (delta > (tick(8) << 32)) return false;
    const tick offset = (delta * rate + 0xffffffffULL) >> 32;
    if (frame > ~tick(0) - offset) return false;
    due = frame + offset;
    return true;
}
struct change { word route, value; };
struct group { tick due; word count; change items[4]; };
// Thread-local rehearsal of receiving whole queue slots into an audio calendar.
struct calendar {
    group slots[8];
    size used;
    bool insert(const group& g) noexcept {
        if (!g.count || g.count > 4 || used == 8) return false;
        size i = used++;
        while (i && slots[i - 1].due > g.due) {
            slots[i] = slots[i - 1];
            --i;
        }
        slots[i] = g;
        return true;
    }
    template<class F> void play(tick first, word frames, F apply) noexcept {
        size n = 0;
        while (n < used) {
            const auto& g = slots[n];
            const tick offset = g.due < first ? 0 : g.due - first;
            if (offset >= frames) break;
            for (word i = 0; i < g.count; ++i) apply(word(offset), g.items[i]);
            ++n;
        }
        if (n) {
            for (size i = n; i < used; ++i) slots[i - n] = slots[i];
            used -= n;
        }
    }
};
} // namespace sketch
