// Copyright 2026 Timothy Place
#include "link.h"

int main() {
    // ANCHOR: exchange_gain
    synth::cable      wire;
    const auto&       gain = synth::controls[0];
    grin::observation before{}, accepted{}, after{};
    if (!wire.exchange(grin::intent::get, gain, 0.F, 1, before)
        || !wire.exchange(grin::intent::set, gain, 0.5F, 2, accepted)
        || !wire.exchange(grin::intent::get, gain, 0.F, 3, after)) {
        return 1;
    }
    // ANCHOR_END: exchange_gain
    if (before.value.revision != 0 || grin::differs(before.value.value, gain.initial) || accepted.value.revision != 1
        || grin::differs(accepted.value.value, 0.5F) || after.value.revision != accepted.value.revision
        || grin::differs(after.value.value, accepted.value.value)) {
        return 2;
    }
    return 0;
}
