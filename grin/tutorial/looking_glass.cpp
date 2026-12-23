// Copyright 2026 Timothy Place
#include "link.h"

namespace {
    bool can_bind(const grin::parameter& wanted) {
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
                return true;
            }
            // ANCHOR_END: discover
        }
        return false;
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
    auto other    = panel::gain;
    other.units   = grin::unit::decibels;
    auto unknown  = panel::gain;
    unknown.units = grin::unit::unspecified;
    if (!can_bind(panel::gain) || can_bind(other) || can_bind(unknown)) {
        return 1;
    }
    std::puts("/synth/gain matches linear, rejects dB");

    // ANCHOR: watch
    synth::cable      wire;
    grin::observation first{}, accepted{}, change{};
    if (!wire.exchange(grin::watch(), panel::gain, 1, first)
        || !wire.exchange(grin::set(0.5F), panel::gain, 2, accepted)) {
        return 2;
    }
    grin::bytes update{};
    if (poll(wire, first.request, 3, update) != grin::outcome::ok || !update.size
        || !wire.collect(first.request, 3, update, change)) {
        return 3;
    }
    // ANCHOR_END: watch
    if (first.value.revision != 0 || grin::differs(first.value.value, panel::gain.initial)
        || accepted.request.id == first.request.id || change.value.revision != 1
        || change.value.revision != accepted.value.revision || grin::differs(change.value.value, 0.5F)) {
        return 4;
    }
    if (poll(wire, first.request, 4, update) != grin::outcome::ok || update.size || !stop(wire, first.request)) {
        return 5;
    }
    return 0;
}
