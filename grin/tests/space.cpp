// Copyright 2026 Timothy Place
#include "grin/space.h"
namespace {
    using namespace grin;
    constexpr auto           gain  = leaf("gain", "f", operation::parameter, true, true, true);
    constexpr auto           reset = leaf("reset", "", operation::invoke, false, true, false);
    constexpr auto           meter = leaf("peak", "f", operation::observation, true, false, true);
    constexpr auto           rack  = indexed<16>("channel", 1, compose(gain, reset, group("meters", meter)));
    constexpr declared<rack> published{};
    constexpr byte           peak[] = "/channel/16/meters/peak";
    static_assert(published.count == 48 && equal(published.nodes[47].path, {peak, sizeof(peak) - 1}));
    static_assert(compose().valid() && group("empty").valid());
    constexpr auto bad_space = compose(gain, gain);
    static_assert(!bad_space.valid());
    static_assert(!group("a/b", gain).valid());
    static_assert(!indexed<2>("x", 0xffffffffU, gain).valid());
    static_assert(!leaf("reset", "", operation::invoke, true, true, false).valid());
    constexpr char missing_nul[] = {'f', 'i'};
    constexpr auto truncated     = leaf("gain", missing_nul, operation::parameter, true, true, true);
    static_assert(!truncated.complete && !truncated.valid());
    static_assert(!group("synth", truncated).valid());
    constexpr auto incomplete = group("a/b", compose());
    static_assert(!incomplete.complete && incomplete.count == 0);
#ifdef GRIN_NEGATIVE
    constexpr auto              invalid = compose(gain, gain);
    constexpr declared<invalid> duplicate{};
#endif
} // namespace
int main() {
    registry<2> live{};
    const auto  rogue = leaf("gain", "f", static_cast<operation>(255), true, true, false);
    if (rogue.valid() || live.publish(rogue.entries.data(), 1)) {
        return 6;
    }
    registry<2>::lease previous{}, current{};
    if (live.acquire(previous) || !live.publish(gain) || !live.acquire(previous)) {
        return 1;
    }
    auto partial     = gain;
    partial.complete = false;
    if (live.publish(truncated) || live.publish(truncated.entries.data(), 1) || live.publish(partial)
        || live.publish(incomplete) || live.publish(rack) || live.publish(bad_space)
        || live.generation() != previous.generation()) {
        return 7;
    }
    if (!live.publish(reset.entries.data(), 1) || !live.acquire(current)
        || previous.generation() == live.generation()) {
        return 2;
    }
    if (!previous.at(0) || !previous.at(0)->observable || !current.at(0) || current.at(0)->observable
        || live.publish(nullptr, 0)) {
        return 3;
    }
    previous.release();
    const auto bad = compose(meter, meter);
    if (live.publish(bad.entries.data(), 2) || live.generation() != current.generation()) {
        return 4;
    }
    if (!live.publish(nullptr, 0) || current.at(1) || current.size() != 1) {
        return 5;
    }
    current.release();
    if (!live.publish(compose()) || live.generation() != 4) {
        return 8;
    }
    return 0;
}
