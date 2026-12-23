// Copyright 2026 Timothy Place
#include "link.h"

int main() {
    // ANCHOR: exchange_gain
    synth::cable      wire;
    grin::observation before{}, accepted{}, after{};
    if (!wire.exchange(grin::get(), panel::gain, 1, before) || !wire.exchange(grin::set(0.5F), panel::gain, 2, accepted)
        || !wire.exchange(grin::get(), panel::gain, 3, after)) {
        return 1;
    }
    // ANCHOR_END: exchange_gain
    if (before.value.revision != 0 || grin::differs(before.value.value, panel::gain.initial)
        || accepted.value.revision != 1 || grin::differs(accepted.value.value, 0.5F)
        || after.value.revision != accepted.value.revision || grin::differs(after.value.value, accepted.value.value)) {
        return 2;
    }
    return 0;
}
