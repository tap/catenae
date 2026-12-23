// Copyright 2026 Timothy Place
#include <cstdio>

#include "grin/remote.h"
#include "voice.h"

namespace {
    // A trusted link in memory. Both clocks count the same ticks here.
    constexpr grin::binding synth_link{7, 2};

    struct instrument {
        grin::session<1, synth::controls.size()>  host{synth_link.peer, synth_link.session};
        grin::endpoint<synth::controls.size(), 0> state{};

        instrument() noexcept {
            for (std::size_t i = 0; i < synth::controls.size(); ++i) {
                state.hosts[i].target = {synth_link.session, 0, synth::controls[i].initial};
            }
        }

        // ANCHOR: deliver
        grin::outcome deliver(grin::bytes packet, grin::time_tag now, grin::time_tag until, grin::storage dest,
                              grin::bytes& reply) {
            grin::message request{};
            if (!grin::decode(packet, request)) {
                return grin::outcome::malformed;
            }
            return host.request(synth_link.peer, synth_link.session, true, now, until, synth::controls, state.hosts,
                                request, dest, reply);
        }
        // ANCHOR_END: deliver
    };

    bool confirm(grin::remote<1>& client, grin::time_tag now, grin::bytes reply, grin::ticket expected) {
        grin::message     answer{};
        grin::observation seen{};
        return grin::decode(reply, answer) && client.receive(synth_link, now, answer, seen) == grin::control_result::ok
               && expected.accepts(seen.request) && seen.value.revision == 1 && !grin::differs(seen.value.value, 0.5F);
    }
} // namespace


int main() {
    // ANCHOR: send
    instrument      synth_host;
    grin::remote<1> client{synth_link};
    const auto&     gain = synth::controls[0];
    grin::byte      saved[40]{};
    grin::bytes     write{};
    grin::ticket    edit{};
    if (client.submit(grin::intent::set, gain, 0.5F, 1, 10, {saved, sizeof saved}, write, edit) != grin::outcome::ok) {
        return 1;
    }
    // ANCHOR_END: send

    // The harness keeps a copy of the lost receipt solely to compare the two encodings.
    grin::byte          first[48]{}, second[48]{};
    const grin::storage inbox{second, sizeof second};
    grin::bytes         lost{}, replay{};
    const auto&         target = synth_host.state.hosts[0].target;
    if (synth_host.deliver(write, 1, 5, {first, sizeof first}, lost) != grin::outcome::ok || target.revision != 1) {
        return 2;
    }

    grin::byte   buffer[32]{};
    grin::bytes  read{};
    grin::ticket query{};
    const auto   ask = [&](grin::time_tag now) {
        return client.submit(grin::intent::get, gain, 0.F, now, 10, {buffer, sizeof buffer}, read, query);
    };
    if (ask(2) != grin::outcome::busy) {
        return 3;
    }

    // ANCHOR: retry
    if (synth_host.deliver(write, 3, 9, inbox, replay) != grin::outcome::ok || !grin::equal(lost, replay)
        || !confirm(client, 3, replay, edit) || target.revision != 1) {
        return 4;
    }
    // ANCHOR_END: retry
    const auto accepted_size = replay.size;

    // ANCHOR: expire
    grin::bytes reply{};
    if (ask(4) != grin::outcome::ok || synth_host.deliver(read, 4, 9, inbox, reply) != grin::outcome::busy) {
        return 5;
    }
    if (synth_host.deliver(write, 5, 9, inbox, reply) != grin::outcome::expired) {
        return 6;
    }
    if (synth_host.deliver(read, 6, 9, inbox, reply) != grin::outcome::ok || !confirm(client, 6, reply, query)) {
        return 7;
    }
    // ANCHOR_END: expire

    if (edit.id != 1 || query.id != 2 || target.revision != 1 || grin::differs(target.value, 0.5F) || write.size != 40
        || accepted_size != 48 || read.size != 32 || reply.size != 44) {
        return 8;
    }
    std::printf("set %zu bytes, accepted %zu bytes, identical replay, revision %lu\n", write.size, accepted_size,
                static_cast<unsigned long>(target.revision));
    std::printf("client busy at 2, host busy at 4, old ID expired at 5\n");
    std::printf("get %zu bytes, value %zu bytes, ID %lu reads %.2f\n", read.size, reply.size,
                static_cast<unsigned long>(query.id), static_cast<double>(target.value));
}
