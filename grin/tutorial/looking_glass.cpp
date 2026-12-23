// Copyright 2026 Timothy Place
#include "link.h"

namespace {
    const grin::parameter* discover(const grin::parameter& wanted) {
        static_assert(synth::controls.size() == synth::published.count);
        constexpr grin::byte tag[] = "f";
        for (std::size_t i = 0; i < synth::published.count; ++i) {
            // ANCHOR: discover
            const auto& method  = synth::published.nodes[i];
            const auto& access  = synth::voice.entries[i];
            const auto& offered = synth::controls[i];
            if (method.role == grin::operation::parameter && grin::equal(method.path, wanted.path)
                && grin::equal(method.signature, {tag, 1}) && access.readable && access.observable && access.writable
                && offered.writable && grin::compare(wanted, offered) == grin::compatibility::compatible) {
                return &offered;
            }
            // ANCHOR_END: discover
        }
        return nullptr;
    }

    grin::outcome poll(synth::cable& wire, grin::ticket watch, grin::time_tag now, grin::bytes& update) {
        const auto link = wire.link;
        return wire.host.poll(link.peer, link.session, true, now, watch.id, synth::controls, wire.instrument.hosts,
                              {wire.incoming, sizeof wire.incoming}, update);
    }

    bool stop(synth::cable& wire, grin::ticket watch) {
        grin::bytes packet{}, reply{};
        if (wire.controller.unwatch(watch, 5, {wire.outgoing, sizeof wire.outgoing}, packet) != grin::outcome::ok
            || !wire.serve(packet, 5, reply) || reply.size || poll(wire, watch, 6, reply) != grin::outcome::expired) {
            return false;
        }
        std::puts("no reply, watch closed");
        return true;
    }
} // namespace

int main() {
    constexpr grin::byte  path[] = "/synth/gain";
    const grin::parameter fader{
        {path, sizeof path - 1}, grin::unit::linear, 0.F, 1.F, 1.F, grin::range_policy::reject, true};
    auto other       = fader;
    other.units      = grin::unit::decibels;
    const auto* gain = discover(fader);
    if (!gain || discover(other)) {
        return 1;
    }
    std::puts("/synth/gain matches linear, rejects dB");

    // ANCHOR: watch
    synth::cable      wire;
    grin::observation first{}, accepted{}, change{};
    if (!wire.exchange(grin::intent::watch, *gain, 0.F, 1, first)
        || !wire.exchange(grin::intent::set, *gain, 0.5F, 2, accepted)) {
        return 2;
    }
    grin::bytes update{};
    if (poll(wire, first.request, 3, update) != grin::outcome::ok || !update.size
        || !wire.collect(first.request, 3, update, change)) {
        return 3;
    }
    // ANCHOR_END: watch
    if (first.value.revision != 0 || grin::differs(first.value.value, gain->initial)
        || accepted.request.id == first.request.id || change.value.revision != 1
        || change.value.revision != accepted.value.revision || grin::differs(change.value.value, 0.5F)) {
        return 4;
    }
    if (poll(wire, first.request, 4, update) != grin::outcome::ok || update.size || !stop(wire, first.request)) {
        return 5;
    }
    return 0;
}
